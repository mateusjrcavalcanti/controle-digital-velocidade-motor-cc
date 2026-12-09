/*
 * Máquina de estados de segurança.
 * Só ARM e START explícitos permitem atuação; ESTOP e falhas permanecem travados até RESET_FAULT.
 */
#include "safety_fsm.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static float clamp_f(float v, float lo, float hi) {
    if (v < lo) {
        return lo;
    }
    if (v > hi) {
        return hi;
    }
    return v;
}

bool safety_limits_valid(const SafetyLimits *limits) {
    if (limits == NULL) {
        return false;
    }
    if (!isfinite(limits->max_rpm) || !isfinite(limits->min_duty) ||
        !isfinite(limits->max_duty) || !isfinite(limits->max_duty_ramp_per_s) ||
        !isfinite(limits->max_run_duration_s) || !isfinite(limits->stall_duty_threshold) ||
        !isfinite(limits->min_stall_rpm)) {
        return false;
    }
    if (limits->max_rpm <= 0.0f || limits->min_duty < 0.0f ||
        limits->max_duty > 1.0f || limits->max_duty < limits->min_duty ||
        limits->max_duty_ramp_per_s <= 0.0f || limits->max_run_duration_s <= 0.0f ||
        limits->heartbeat_timeout_us == 0U || limits->startup_stall_timeout_us == 0U) {
        return false;
    }
    return true;
}

void safety_init(SafetyContext *ctx, uint64_t now_us) {
    if (ctx == NULL) {
        return;
    }
    *ctx = (SafetyContext){0};
    ctx->state = SAFETY_BOOT;
    ctx->target_mode = MODE_IDLE;
    ctx->last_heartbeat_us = now_us;
    ctx->config_version = 1U;
    (void)snprintf(ctx->active_config_id, sizeof(ctx->active_config_id), "cfg-0");
    ctx->limits = (SafetyLimits){
        .max_rpm = 6000.0f,
        .min_duty = 0.0f,
        .max_duty = 0.75f, /* Limite conservador para os primeiros ensaios na bancada */
        .max_duty_ramp_per_s = 1.0f,
        .max_run_duration_s = 60.0f,
        .startup_stall_timeout_us = 1500000U,
        .heartbeat_timeout_us = 2000000U,
        .stall_duty_threshold = 0.15f,
        .min_stall_rpm = 10.0f,
    };
}

void safety_boot_complete(SafetyContext *ctx, uint64_t now_us) {
    if (ctx == NULL || ctx->state != SAFETY_BOOT) {
        return;
    }
    ctx->state = SAFETY_IDLE;
    ctx->target_mode = MODE_IDLE;
    ctx->armed = false;
    ctx->last_duty = 0.0f;
    ctx->last_heartbeat_us = now_us;
}

bool safety_set_mode(SafetyContext *ctx, SafetyMode mode) {
    if (ctx == NULL || ctx->fault_mask != FAULT_NONE) {
        return false;
    }
    if (ctx->state == SAFETY_DESIGN && mode == MODE_IDLE) {
        ctx->state = SAFETY_IDLE;
        ctx->target_mode = MODE_IDLE;
        ctx->armed = false;
        return true;
    }
    if (ctx->state != SAFETY_IDLE) return false;
    ctx->target_mode = mode;
    if (mode == MODE_DESIGN || mode == MODE_IDLE) {
        ctx->armed = false;
    }
    if (mode == MODE_DESIGN) {
        ctx->state = SAFETY_DESIGN;
    }
    return true;
}

bool safety_set_limits(SafetyContext *ctx, const SafetyLimits *limits) {
    if (ctx == NULL || ctx->state != SAFETY_IDLE || !safety_limits_valid(limits)) {
        return false;
    }
    ctx->limits = *limits;
    return true;
}

bool safety_set_checklist(SafetyContext *ctx, bool checklist_ok) {
    if (ctx == NULL || ctx->state != SAFETY_IDLE) {
        return false;
    }
    ctx->checklist_ok = checklist_ok;
    if (!checklist_ok) {
        ctx->armed = false;
    }
    return true;
}

bool safety_arm(SafetyContext *ctx) {
    if (ctx == NULL || ctx->state != SAFETY_IDLE || ctx->fault_mask != FAULT_NONE) {
        return false;
    }
    if (!ctx->checklist_ok ||
        ctx->target_mode == MODE_IDLE || ctx->target_mode == MODE_DESIGN) {
        return false;
    }
    ctx->armed = true;
    return true;
}

bool safety_start(SafetyContext *ctx, uint64_t now_us) {
    if (ctx == NULL || ctx->fault_mask != FAULT_NONE) {
        return false;
    }
    if (ctx->state != SAFETY_IDLE || !ctx->armed || !ctx->heartbeat_seen ||
        now_us < ctx->last_heartbeat_us ||
        now_us - ctx->last_heartbeat_us > ctx->limits.heartbeat_timeout_us) {
        return false;
    }
    switch (ctx->target_mode) {
        case MODE_MANUAL:
            ctx->state = SAFETY_MANUAL;
            break;
        case MODE_IDENTIFICATION:
            ctx->state = SAFETY_IDENTIFICATION;
            break;
        case MODE_PID:
            ctx->state = SAFETY_PID;
            break;
        default:
            return false;
    }
    ctx->run_start_us = now_us;
    ctx->active_drive_timer_running = false;
    ctx->last_duty = 0.0f;
    return true;
}

void safety_stop(SafetyContext *ctx) {
    if (ctx == NULL) {
        return;
    }
    ctx->armed = false;
    ctx->active_drive_timer_running = false;
    ctx->last_duty = 0.0f;
    if (ctx->state != SAFETY_FAULT && ctx->state != SAFETY_BOOT) {
        ctx->state = SAFETY_IDLE;
    }
}

void safety_estop(SafetyContext *ctx) {
    if (ctx == NULL) {
        return;
    }
    ctx->fault_mask |= FAULT_ESTOP;
    ctx->armed = false;
    ctx->active_drive_timer_running = false;
    ctx->last_duty = 0.0f;
    ctx->state = SAFETY_FAULT;
}

void safety_trigger_fault(SafetyContext *ctx, uint32_t fault_flag) {
    if (ctx == NULL || fault_flag == FAULT_NONE) {
        return;
    }
    ctx->fault_mask |= fault_flag;
    ctx->armed = false;
    ctx->active_drive_timer_running = false;
    ctx->last_duty = 0.0f;
    ctx->state = SAFETY_FAULT;
}

bool safety_reset_fault(SafetyContext *ctx, uint64_t now_us) {
    if (ctx == NULL || ctx->state != SAFETY_FAULT) {
        return false;
    }
    ctx->fault_mask = FAULT_NONE;
    ctx->armed = false;
    ctx->active_drive_timer_running = false;
    ctx->last_duty = 0.0f;
    ctx->target_mode = MODE_IDLE;
    ctx->state = SAFETY_IDLE;
    ctx->last_heartbeat_us = now_us;
    ctx->heartbeat_seen = false;
    return true;
}

void safety_heartbeat(SafetyContext *ctx, uint64_t now_us) {
    if (ctx == NULL) {
        return;
    }
    ctx->last_heartbeat_us = now_us;
    ctx->heartbeat_seen = true;
}

bool safety_is_motor_allowed(const SafetyContext *ctx) {
    if (ctx == NULL || ctx->fault_mask != FAULT_NONE) {
        return false;
    }
    return (ctx->state == SAFETY_MANUAL) ||
           (ctx->state == SAFETY_IDENTIFICATION) ||
           (ctx->state == SAFETY_PID);
}

bool safety_is_idle(const SafetyContext *ctx) {
    if (ctx == NULL) {
        return false;
    }
    return ctx->state == SAFETY_IDLE;
}

void safety_check_tick(SafetyContext *ctx,
                       uint64_t now_us,
                       float current_rpm,
                       bool rpm_valid,
                       float requested_duty) {
    if (ctx == NULL || ctx->state == SAFETY_BOOT || ctx->state == SAFETY_FAULT) {
        return;
    }

    if (ctx->heartbeat_seen &&
        now_us > ctx->last_heartbeat_us &&
        (now_us - ctx->last_heartbeat_us) > (uint64_t)ctx->limits.heartbeat_timeout_us) {
        if (safety_is_motor_allowed(ctx)) {
            safety_trigger_fault(ctx, FAULT_HEARTBEAT_TIMEOUT);
            return;
        }
    }

    if (!safety_is_motor_allowed(ctx)) {
        return;
    }

    if (!isfinite(requested_duty) || !isfinite(current_rpm)) {
        safety_trigger_fault(ctx, FAULT_MATH_NAN);
        return;
    }

    if (rpm_valid && current_rpm > ctx->limits.max_rpm) {
        safety_trigger_fault(ctx, FAULT_OVERSPEED);
        return;
    }

    uint64_t max_run_us = (uint64_t)(ctx->limits.max_run_duration_s * 1000000.0f);
    if (now_us > ctx->run_start_us && (now_us - ctx->run_start_us) > max_run_us) {
        safety_trigger_fault(ctx, FAULT_DURATION_LIMIT);
        return;
    }

    if (requested_duty >= ctx->limits.stall_duty_threshold) {
        if (!ctx->active_drive_timer_running) {
            ctx->active_drive_timer_running = true;
            ctx->active_drive_start_us = now_us;
        } else if ((!rpm_valid || current_rpm < ctx->limits.min_stall_rpm) &&
                   (now_us - ctx->active_drive_start_us) > (uint64_t)ctx->limits.startup_stall_timeout_us) {
            safety_trigger_fault(ctx, FAULT_SENSOR_MISSING);
            return;
        }
    } else {
        ctx->active_drive_timer_running = false;
    }
}

float safety_apply_duty_limits(SafetyContext *ctx, float desired_duty, float dt_s) {
    if (ctx == NULL || !safety_is_motor_allowed(ctx) ||
        !isfinite(desired_duty) || !isfinite(dt_s) || dt_s <= 0.0f) {
        if (ctx != NULL) {
            ctx->last_duty = 0.0f;
        }
        return 0.0f;
    }

    float target = clamp_f(desired_duty, ctx->limits.min_duty, ctx->limits.max_duty);
    float max_step = ctx->limits.max_duty_ramp_per_s * dt_s;
    float diff = target - ctx->last_duty;
    if (diff > max_step) {
        target = ctx->last_duty + max_step;
    } else if (diff < -max_step) {
        target = ctx->last_duty - max_step;
    }
    target = clamp_f(target, ctx->limits.min_duty, ctx->limits.max_duty);
    ctx->last_duty = target;
    return target;
}

const char *safety_state_name(SafetyState state) {
    switch (state) {
        case SAFETY_BOOT: return "BOOT";
        case SAFETY_IDLE: return "IDLE";
        case SAFETY_MANUAL: return "MANUAL";
        case SAFETY_IDENTIFICATION: return "IDENTIFICATION";
        case SAFETY_DESIGN: return "DESIGN";
        case SAFETY_PID: return "PID";
        case SAFETY_FAULT: return "FAULT";
        default: return "UNKNOWN";
    }
}

const char *safety_mode_name(SafetyMode mode) {
    switch (mode) {
        case MODE_IDLE: return "IDLE";
        case MODE_MANUAL: return "MANUAL";
        case MODE_IDENTIFICATION: return "IDENTIFICATION";
        case MODE_DESIGN: return "DESIGN";
        case MODE_PID: return "PID";
        default: return "UNKNOWN";
    }
}

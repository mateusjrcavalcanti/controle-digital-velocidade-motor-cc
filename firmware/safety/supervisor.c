/*
 * Estado da aplicação e ciclo de controle de 20 ms.
 * O firmware atualiza medição, PID, limites, PWM e telemetria sem alocação dinâmica.
 */
#include "supervisor.h"
#include "board_config.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static uint64_t app_now_us(const ControllerApp *app) {
    if (app != NULL && app->hal.get_time_us != NULL) {
        return app->hal.get_time_us(app->hal.ctx);
    }
    return 0ULL;
}

static void app_force_safe_hw(ControllerApp *app) {
    if (app == NULL) {
        return;
    }
    if (app->hal.force_safe_outputs != NULL) {
        app->hal.force_safe_outputs(app->hal.ctx);
    } else {
        if (app->hal.set_pwm_duty != NULL) {
            app->hal.set_pwm_duty(app->hal.ctx, 0.0f);
        }
        if (app->hal.set_bridge_enable != NULL) {
            app->hal.set_bridge_enable(app->hal.ctx, false);
        }
    }
}

static void app_emit_line(ControllerApp *app, int len) {
    if (app == NULL || len <= 0 || app->hal.tx_line == NULL) {
        return;
    }
    if (!app->hal.tx_line(app->hal.ctx, app->tx_scratch, (size_t)len)) {
        app->dropped++;
    }
}

void app_init(ControllerApp *app, const BoardHal *hal) {
    if (app == NULL) {
        return;
    }
    *app = (ControllerApp){0};
    if (hal != NULL) {
        app->hal = *hal;
    }

    uint64_t now_us = app_now_us(app);
    safety_init(&app->safety, now_us);
    encoder_init(&app->enc_state);
    app->enc_cfg = (EncoderConfig){
        .ppr = 2U,
        .timer_freq_hz = 1000000U,
        .min_delta_ticks = 200U,
        .timeout_us = 500000U,
        .iir_alpha = 0.35f,
    };

    app->active_pid = (PidParams){
        .kp = 0.0,
        .ki = 0.0,
        .kd = 0.0,
        .tf = 0.02,
        .kaw = 1.0,
        .ts = 0.02,
        .u_min = 0.0,
        .u_max = 0.75,
        .u_bias = 0.0,
    };
    pid_reset(&app->pid_state);

    app->session_id = 1U;
    app->telemetry_enabled = true;
    app->prev_control_state = SAFETY_BOOT;

    app_force_safe_hw(app);
    safety_boot_complete(&app->safety, now_us);
}

void app_on_ic_edge(ControllerApp *app, uint32_t timer_ticks_u32) {
    if (app == NULL) {
        return;
    }
    uint64_t now_us = app_now_us(app);
    encoder_on_ic_edge(&app->enc_state, &app->enc_cfg, timer_ticks_u32, now_us);
}

void app_control_tick(ControllerApp *app, float dt_s) {
    if (app == NULL) {
        return;
    }

    uint64_t now_us = app_now_us(app);
    if (app->control_last_start_us != 0ULL && now_us >= app->control_last_start_us) {
        uint64_t period = now_us - app->control_last_start_us;
        uint64_t jitter = period > 20000ULL ? period - 20000ULL : 20000ULL - period;
        if (jitter > app->control_max_jitter_us) {
            app->control_max_jitter_us = jitter > UINT32_MAX ? UINT32_MAX : (uint32_t)jitter;
        }
    }
    app->control_last_start_us = now_us;
    EncoderSample enc = encoder_sample(&app->enc_state, &app->enc_cfg, now_us);

    float desired_duty = 0.0f;
    float p_term = 0.0f;
    float i_term = 0.0f;
    float d_term = 0.0f;
    float err = 0.0f;
    bool saturated = false;
    float active_dist = 0.0f;

    if (now_us < app->disturbance_end_us && safety_is_motor_allowed(&app->safety)) {
        active_dist = app->disturbance_duty;
    } else {
        app->disturbance_duty = 0.0f;
        app->disturbance_end_us = 0ULL;
    }

    if (safety_is_motor_allowed(&app->safety)) {
        if (app->safety.state == SAFETY_PID) {
            if (app->prev_control_state != SAFETY_PID) {
                if (!pid_init_bumpless(&app->pid_state,
                                       &app->active_pid,
                                       (double)enc.rpm_filtered,
                                       (double)app->safety.last_duty,
                                       (double)app->target_rpm - (double)enc.rpm_filtered)) {
                    safety_trigger_fault(&app->safety, FAULT_MATH_NAN);
                }
            }
            if (app->safety.state == SAFETY_PID) {
                PidParams run_pid = app->active_pid;
                run_pid.ts = (double)dt_s;
                run_pid.u_min = (double)app->safety.limits.min_duty;
                run_pid.u_max = (double)app->safety.limits.max_duty;
                if (app->use_pi_baseline) {
                    run_pid.kd = 0.0;
                }
                PidOutput pout = pid_step(&app->pid_state,
                                          &run_pid,
                                          (double)app->target_rpm,
                                          (double)enc.rpm_filtered);
                if (!pout.valid) {
                    safety_trigger_fault(&app->safety, FAULT_MATH_NAN);
                } else {
                    desired_duty = (float)pout.u;
                    p_term = (float)pout.p_term;
                    i_term = (float)pout.i_term;
                    d_term = (float)pout.d_term;
                    err = app->target_rpm - enc.rpm_filtered;
                    saturated = pout.saturated;
                }
            }
        } else {
            desired_duty = app->manual_duty;
        }
    }

    float combined_duty = desired_duty + active_dist;
    safety_check_tick(&app->safety, now_us, enc.rpm_filtered, enc.rpm_valid, combined_duty);

    float applied_duty = 0.0f;
    if (safety_is_motor_allowed(&app->safety)) {
        applied_duty = safety_apply_duty_limits(&app->safety, combined_duty, dt_s);
        if (app->hal.set_bridge_enable != NULL) {
            app->hal.set_bridge_enable(app->hal.ctx, true);
        }
        if (app->hal.set_pwm_duty != NULL) {
            app->hal.set_pwm_duty(app->hal.ctx, applied_duty);
        }
        if (app->safety.state == SAFETY_IDENTIFICATION &&
            app->id_recording &&
            app->id_sample_count < ID_MAX_SAMPLES) {
            double t_rel = (double)(now_us - app->id_start_us) * 1e-6;
            app->id_samples[app->id_sample_count++] = (IdSample){
                .t_s = t_rel,
                .u = (double)applied_duty,
                .y = (double)enc.rpm_filtered,
            };
        }
    } else {
        app_force_safe_hw(app);
        pid_reset(&app->pid_state);
    }

    app->prev_control_state = app->safety.state;
    app->seq++;
    app->last_telemetry = (TelemetrySample){
        .session_id = app->session_id,
        .seq = app->seq,
        .t_us = now_us,
        .mode = safety_mode_name(app->safety.target_mode),
        .state = safety_state_name(app->safety.state),
        .r_rpm = (app->safety.state == SAFETY_PID) ? app->target_rpm : 0.0f,
        .rpm_raw = enc.rpm_raw,
        .rpm_filtered = enc.rpm_filtered,
        .rpm_valid = enc.rpm_valid,
        .pulse_age_us = enc.pulse_age_us,
        .pulse_count = enc.pulse_count,
        .duty_command = desired_duty,
        .duty_applied = applied_duty,
        .disturbance = active_dist,
        .error = err,
        .p = p_term,
        .i = i_term,
        .d = d_term,
        .saturation = saturated,
        .config_id = app->safety.active_config_id,
        .fault = app->safety.fault_mask,
        .dropped = app->dropped,
        .control_jitter_us = app->control_max_jitter_us,
    };
    uint64_t end_us = app_now_us(app);
    if (end_us >= now_us) {
        uint64_t duration = end_us - now_us;
        if (duration > app->control_max_duration_us) {
            app->control_max_duration_us = duration > UINT32_MAX ? UINT32_MAX : (uint32_t)duration;
        }
    }
    app->last_telemetry.control_duration_us = app->control_max_duration_us;
}

void app_safety_tick(ControllerApp *app) {
    if (app == NULL) {
        return;
    }
    uint64_t now_us = app_now_us(app);
    EncoderSample enc = encoder_sample(&app->enc_state, &app->enc_cfg, now_us);
    safety_check_tick(&app->safety, now_us, enc.rpm_filtered, enc.rpm_valid, app->safety.last_duty);
    if (!safety_is_motor_allowed(&app->safety)) {
        app_force_safe_hw(app);
    }
}

void app_telemetry_tick(ControllerApp *app) {
    if (app == NULL || !app->telemetry_enabled || app->last_telemetry.seq == 0U) {
        return;
    }
    int n = protocol_format_telemetry(app->tx_scratch,
                                      sizeof(app->tx_scratch),
                                      &app->last_telemetry);
    app_emit_line(app, n);
}

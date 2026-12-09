#ifndef FIRMWARE_APP_SAFETY_H
#define FIRMWARE_APP_SAFETY_H

/* Máquina de estados e limites de atuação. FAULT é travado até reset
 * explícito; os tempos recebidos nesta API são monotônicos em microssegundos. */

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    SAFETY_BOOT = 0,
    SAFETY_IDLE,
    SAFETY_MANUAL,
    SAFETY_IDENTIFICATION,
    SAFETY_DESIGN,
    SAFETY_PID,
    SAFETY_FAULT
} SafetyState;

typedef enum {
    MODE_IDLE = 0,
    MODE_MANUAL,
    MODE_IDENTIFICATION,
    MODE_DESIGN,
    MODE_PID
} SafetyMode;

enum {
    FAULT_NONE = 0U,
    FAULT_ESTOP = 1U << 0,
    FAULT_HEARTBEAT_TIMEOUT = 1U << 1,
    FAULT_OVERSPEED = 1U << 2,
    FAULT_SENSOR_MISSING = 1U << 3,
    FAULT_MATH_NAN = 1U << 4,
    FAULT_DURATION_LIMIT = 1U << 5,
    FAULT_OVER_DUTY = 1U << 6,
    FAULT_CONTROL_OVERRUN = 1U << 7
};

typedef struct {
    float max_rpm;
    float min_duty;
    float max_duty;
    float max_duty_ramp_per_s;
    float max_run_duration_s;
    uint32_t startup_stall_timeout_us;
    uint32_t heartbeat_timeout_us;
    float stall_duty_threshold;
    float min_stall_rpm;
} SafetyLimits;

typedef struct {
    SafetyState state;
    SafetyMode target_mode;
    bool armed;
    bool checklist_ok;
    uint32_t fault_mask;
    uint32_t config_version;
    char active_config_id[32];
    uint64_t run_start_us;
    uint64_t active_drive_start_us;
    bool active_drive_timer_running;
    uint64_t last_heartbeat_us;
    bool heartbeat_seen;
    float last_duty;
    SafetyLimits limits;
} SafetyContext;

void safety_init(SafetyContext *ctx, uint64_t now_us);
bool safety_limits_valid(const SafetyLimits *limits);
void safety_boot_complete(SafetyContext *ctx, uint64_t now_us);

bool safety_set_mode(SafetyContext *ctx, SafetyMode mode);
bool safety_set_limits(SafetyContext *ctx, const SafetyLimits *limits);
bool safety_set_checklist(SafetyContext *ctx, bool checklist_ok);
bool safety_arm(SafetyContext *ctx);
bool safety_start(SafetyContext *ctx, uint64_t now_us);
void safety_stop(SafetyContext *ctx);
void safety_estop(SafetyContext *ctx);
bool safety_reset_fault(SafetyContext *ctx, uint64_t now_us);
void safety_heartbeat(SafetyContext *ctx, uint64_t now_us);
void safety_trigger_fault(SafetyContext *ctx, uint32_t fault_flag);

bool safety_is_motor_allowed(const SafetyContext *ctx);
bool safety_is_idle(const SafetyContext *ctx);
void safety_check_tick(SafetyContext *ctx,
                       uint64_t now_us,
                       float current_rpm,
                       bool rpm_valid,
                       float requested_duty);
float safety_apply_duty_limits(SafetyContext *ctx, float desired_duty, float dt_s);

const char *safety_state_name(SafetyState state);
const char *safety_mode_name(SafetyMode mode);

#endif /* FIRMWARE_APP_SAFETY_H */

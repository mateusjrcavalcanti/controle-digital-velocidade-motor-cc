#ifndef FIRMWARE_APP_CONTROLLER_APP_H
#define FIRMWARE_APP_CONTROLLER_APP_H

#include "bsp_hal.h"
#include "encoder.h"
#include "identification.h"
#include "pid_controller.h"
#include "protocol.h"
#include "root_locus.h"
#include "safety_fsm.h"
#include "simulation.h"
#include "tustin.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define APP_MAX_RESULT_CHUNKS 8U
#define APP_CHUNK_JSON_CAP 640U

typedef enum {
    JOB_NONE = 0,
    JOB_FIT_MODEL,
    JOB_DESIGN_LR,
    JOB_SIMULATE
} AppJobType;

typedef struct {
    uint32_t job_id;
    AppJobType type;
    bool pending;
    bool cancel_requested;
    bool has_result;
    char origin[16];
    char unit[24];
    uint32_t chunk_count;
    char chunks[APP_MAX_RESULT_CHUNKS][APP_CHUNK_JSON_CAP];
    double req_overshoot_pct;
    double req_settling_s;
    double req_step_time_s;
    SimConfig sim_cfg;
} AppMathJob;

typedef struct {
    BoardHal hal;
    SafetyContext safety;
    EncoderConfig enc_cfg;
    EncoderState enc_state;

    PidParams active_pid;
    PidState pid_state;
    TustinCoeffs active_tustin;
    bool use_pi_baseline;
    bool has_applied_design;

    float manual_duty;
    float target_rpm;
    float disturbance_duty;
    uint64_t disturbance_end_us;

    uint32_t session_id;
    uint32_t seq;
    uint32_t dropped;
    bool telemetry_enabled;
    SafetyState prev_control_state;

    IdSample id_samples[ID_MAX_SAMPLES];
    size_t id_sample_count;
    uint64_t id_start_us;
    double id_step_time_s;
    double id_u0;
    double id_u1;
    bool id_recording;

    FopdtModel active_model;
    char active_model_id[32];
    uint32_t model_counter;

    RlDesignResult active_lr;
    char active_design_id[32];
    uint32_t design_counter;
    RlCandidate selected_candidate;
    bool has_selected_candidate;

    SimResult last_sim;
    AppMathJob job;
    uint32_t job_counter;

    TelemetrySample last_telemetry;
    char tx_scratch[PROTOCOL_MAX_FRAME_BYTES + 1U];
} ControllerApp;

void app_init(ControllerApp *app, const BoardHal *hal);
void app_on_ic_edge(ControllerApp *app, uint32_t timer_ticks_u32);
void app_control_tick(ControllerApp *app, float dt_s);
void app_safety_tick(ControllerApp *app);
void app_telemetry_tick(ControllerApp *app);
bool app_math_step(ControllerApp *app);
void app_process_rx_line(ControllerApp *app, const char *line, size_t len);

#endif /* FIRMWARE_APP_CONTROLLER_APP_H */

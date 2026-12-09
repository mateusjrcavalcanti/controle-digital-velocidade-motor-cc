#ifndef FIRMWARE_APP_CONTROLLER_APP_H
#define FIRMWARE_APP_CONTROLLER_APP_H

/* Integra hardware, segurança, controle e protocolo sem alocação dinâmica.
 * O chamador executa os ticks no laço principal e respeita seu prazo. */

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

/* Reserva estática: 80 blocos menores que o quadro JSON Lines de 1024 bytes. */
#define APP_MAX_RESULT_CHUNKS 80U
#define APP_CHUNK_JSON_CAP 640U

typedef enum {
    JOB_NONE = 0,
    JOB_FIT_MODEL,
    JOB_DESIGN_LR,
    JOB_SIMULATE
} AppJobType;

typedef struct {
    /* Estado do job e posição de envio; bloco sem espaço USB é tentado novamente. */
    uint32_t job_id;
    AppJobType type;
    bool pending;
    bool cancel_requested;
    bool has_result;
    char origin[16];
    char unit[24];
    uint32_t chunk_count;
    uint32_t next_emit_chunk;
    char chunks[APP_MAX_RESULT_CHUNKS][APP_CHUNK_JSON_CAP];
    double req_overshoot_pct;
    double req_settling_s;
    double req_step_time_s;
    SimConfig sim_cfg;
} AppMathJob;

typedef struct {
    /* Periféricos, segurança e estimador de velocidade. */
    BoardHal hal;
    SafetyContext safety;
    EncoderConfig enc_cfg;
    EncoderState enc_state;

    /* Projeto ativo e estados da malha fechada. */
    PidParams active_pid;
    PidState pid_state;
    TustinCoeffs active_tustin;
    bool use_pi_baseline;
    bool has_applied_design;

    float manual_duty;
    float target_rpm;
    float disturbance_duty;
    uint64_t disturbance_end_us;

    /* Diagnóstico temporal acumulado desde START. */
    uint32_t session_id;
    uint32_t seq;
    uint32_t dropped;
    uint64_t control_last_start_us;
    uint32_t control_max_duration_us;
    uint32_t control_max_jitter_us;
    bool telemetry_enabled;
    SafetyState prev_control_state;

    /* Uma coleta por vez; geração diferente comprova validação independente. */
    IdSample id_samples[ID_MAX_SAMPLES];
    size_t id_sample_count;
    uint64_t id_start_us;
    double id_step_time_s;
    double id_u0;
    double id_u1;
    bool id_recording;

    FopdtModel active_model;
    bool model_validated;
    uint32_t fit_sample_count;
    uint32_t identification_generation;
    uint32_t fit_generation;
    char active_model_id[32];
    uint32_t model_counter;

    /* Resultados científicos mantidos no MCU para envio em blocos. */
    RlDesignResult active_lr;
    char active_design_id[32];
    uint32_t design_counter;
    RlCandidate selected_candidate;
    bool has_selected_candidate;

    SimResult last_sim;
    SimResult last_sim_continuous;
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
void app_result_tx_tick(ControllerApp *app);
void app_replay_result(ControllerApp *app);
void app_process_rx_line(ControllerApp *app, const char *line, size_t len);

#endif /* FIRMWARE_APP_CONTROLLER_APP_H */

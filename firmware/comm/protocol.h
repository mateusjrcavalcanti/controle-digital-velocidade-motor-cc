#ifndef FIRMWARE_APP_PROTOCOL_H
#define FIRMWARE_APP_PROTOCOL_H

/* Protocolo JSON Lines versão 1. Cada quadro tem no máximo 1024 bytes;
 * funções formatadoras retornam o tamanho escrito ou erro. */

#include "safety_fsm.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PROTOCOL_VERSION 1U
#define PROTOCOL_MAX_FRAME_BYTES 1024U

typedef enum {
    CMD_INVALID = 0,
    CMD_STATUS,
    CMD_STOP,
    CMD_ESTOP,
    CMD_RESET_FAULT,
    CMD_ARM,
    CMD_START,
    CMD_MODE,
    CMD_SET_DUTY,
    CMD_SET_RPM,
    CMD_SET_PPR,
    CMD_SET_LIMITS,
    CMD_IDENTIFY_START,
    CMD_IDENTIFY_STOP,
    CMD_FIT_MODEL,
    CMD_VALIDATE_MODEL,
    CMD_DESIGN_LR,
    CMD_SELECT_CANDIDATE,
    CMD_DISCRETIZE_TUSTIN,
    CMD_SIMULATE,
    CMD_APPLY_DESIGN,
    CMD_GET_RESULT,
    CMD_DISTURBANCE,
    CMD_HEARTBEAT,
    CMD_TELEMETRY
} ProtocolCmdType;

typedef struct {
    /* has_* diferencia argumento ausente de zero informado pelo navegador. */
    bool has_duty;
    double duty;
    bool has_rpm;
    double rpm;
    bool has_ppr;
    uint32_t ppr;
    bool has_overshoot_pct;
    double overshoot_pct;
    bool has_settling_s;
    double settling_s;
    bool has_ts_s;
    double ts_s;
    bool has_kaw;
    double kaw;
    bool has_duration_s;
    double duration_s;
    bool has_u0;
    double u0;
    bool has_u1;
    double u1;
    bool has_max_rpm;
    double max_rpm;
    bool has_max_duty;
    double max_duty;
    bool has_candidate_index;
    uint32_t candidate_index;
    bool has_job_id;
    uint32_t job_id;
    bool has_chunk_index;
    uint32_t chunk_index;
    bool has_checklist_ok;
    bool checklist_ok;
    bool has_enable;
    bool enable;
    bool has_pi_baseline;
    bool pi_baseline;
    char mode[24];
    char model_id[32];
    char design_id[32];
    char config_id[32];
} ProtocolArgs;

typedef struct {
    /* Comando validado sintaticamente e correlacionado por id. */
    uint32_t version;
    uint32_t id;
    ProtocolCmdType cmd;
    char cmd_name[24];
    ProtocolArgs args;
    bool valid;
} ProtocolCommand;

typedef struct {
    /* Instantâneo enviado ao site a 20 Hz; valores em RPM, duty e microssegundos. */
    uint32_t session_id;
    uint32_t seq;
    uint64_t t_us;
    const char *mode;
    const char *state;
    float r_rpm;
    float rpm_raw;
    float rpm_filtered;
    bool rpm_valid;
    uint32_t pulse_age_us;
    uint32_t pulse_count;
    float duty_command;
    float duty_applied;
    float disturbance;
    float error;
    float p;
    float i;
    float d;
    bool saturation;
    const char *config_id;
    uint32_t fault;
    uint32_t dropped;
    uint32_t control_duration_us;
    uint32_t control_jitter_us;
} TelemetrySample;

bool protocol_parse_command_line(const char *line, size_t len, ProtocolCommand *out);
const char *protocol_cmd_name(ProtocolCmdType cmd);

int protocol_format_ack(char *buf,
                        size_t cap,
                        uint32_t id,
                        const char *cmd,
                        const char *detail);

int protocol_format_error(char *buf,
                          size_t cap,
                          uint32_t id,
                          const char *code,
                          const char *message);

int protocol_format_status(char *buf,
                           size_t cap,
                           uint32_t id,
                           const SafetyContext *safety,
                           uint64_t t_us,
                           uint32_t ppr,
                           const char *model_id,
                           const char *design_id,
                           uint32_t dropped);

int protocol_format_job_progress(char *buf,
                                 size_t cap,
                                 uint32_t job_id,
                                 uint8_t pct,
                                 const char *stage);

int protocol_format_job_result(char *buf,
                               size_t cap,
                               uint32_t job_id,
                               const char *origin,
                               const char *unit,
                               uint32_t chunk_index,
                               uint32_t total_chunks,
                               const char *payload_json);

int protocol_format_job_error(char *buf,
                              size_t cap,
                              uint32_t job_id,
                              const char *code,
                              const char *message);

int protocol_format_telemetry(char *buf, size_t cap, const TelemetrySample *sample);

#endif /* FIRMWARE_APP_PROTOCOL_H */

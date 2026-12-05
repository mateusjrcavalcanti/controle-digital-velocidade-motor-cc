#include "protocol.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *p;
    const char *end;
} JsonCursor;

static void skip_ws(JsonCursor *c) {
    while (c->p < c->end &&
           (*c->p == ' ' || *c->p == '\t' || *c->p == '\r' || *c->p == '\n')) {
        c->p++;
    }
}

static bool parse_json_string(JsonCursor *c, char *out, size_t out_cap) {
    skip_ws(c);
    if (c->p >= c->end || *c->p != '"') {
        return false;
    }
    c->p++;
    size_t len = 0;
    while (c->p < c->end) {
        char ch = *c->p++;
        if (ch == '"') {
            if (out != NULL && out_cap > 0U) {
                out[(len < out_cap) ? len : (out_cap - 1U)] = '\0';
            }
            return true;
        }
        if ((unsigned char)ch < 0x20U) {
            return false;
        }
        if (ch == '\\') {
            if (c->p >= c->end) {
                return false;
            }
            char esc = *c->p++;
            switch (esc) {
                case '"': ch = '"'; break;
                case '\\': ch = '\\'; break;
                case '/': ch = '/'; break;
                case 'b': ch = '\b'; break;
                case 'f': ch = '\f'; break;
                case 'n': ch = '\n'; break;
                case 'r': ch = '\r'; break;
                case 't': ch = '\t'; break;
                default: return false;
            }
        }
        if (out != NULL && len + 1U < out_cap) {
            out[len++] = ch;
        }
    }
    return false;
}

static bool parse_json_number(JsonCursor *c, double *out_val, bool *out_is_int) {
    skip_ws(c);
    if (c->p >= c->end) {
        return false;
    }
    const char *start = c->p;
    if (*c->p == '-') {
        c->p++;
    }
    if (c->p >= c->end || !isdigit((unsigned char)*c->p)) {
        return false;
    }
    if (*c->p == '0') {
        c->p++;
        if (c->p < c->end && isdigit((unsigned char)*c->p)) {
            return false;
        }
    } else {
        while (c->p < c->end && isdigit((unsigned char)*c->p)) {
            c->p++;
        }
    }
    bool is_int = true;
    if (c->p < c->end && *c->p == '.') {
        is_int = false;
        c->p++;
        if (c->p >= c->end || !isdigit((unsigned char)*c->p)) {
            return false;
        }
        while (c->p < c->end && isdigit((unsigned char)*c->p)) {
            c->p++;
        }
    }
    if (c->p < c->end && (*c->p == 'e' || *c->p == 'E')) {
        is_int = false;
        c->p++;
        if (c->p < c->end && (*c->p == '+' || *c->p == '-')) {
            c->p++;
        }
        if (c->p >= c->end || !isdigit((unsigned char)*c->p)) {
            return false;
        }
        while (c->p < c->end && isdigit((unsigned char)*c->p)) {
            c->p++;
        }
    }

    size_t n = (size_t)(c->p - start);
    if (n == 0U || n >= 64U) {
        return false;
    }
    char tmp[64];
    memcpy(tmp, start, n);
    tmp[n] = '\0';

    errno = 0;
    char *endptr = NULL;
    double val = strtod(tmp, &endptr);
    if (errno != 0 || endptr != tmp + n || !isfinite(val)) {
        return false;
    }
    if (out_val != NULL) {
        *out_val = val;
    }
    if (out_is_int != NULL) {
        *out_is_int = is_int;
    }
    return true;
}

static bool parse_json_bool(JsonCursor *c, bool *out_val) {
    skip_ws(c);
    if ((size_t)(c->end - c->p) >= 4U && memcmp(c->p, "true", 4U) == 0) {
        c->p += 4U;
        if (out_val != NULL) {
            *out_val = true;
        }
        return true;
    }
    if ((size_t)(c->end - c->p) >= 5U && memcmp(c->p, "false", 5U) == 0) {
        c->p += 5U;
        if (out_val != NULL) {
            *out_val = false;
        }
        return true;
    }
    return false;
}

static bool skip_json_value(JsonCursor *c, int depth);

static bool skip_json_array(JsonCursor *c, int depth) {
    if (depth > 8) {
        return false;
    }
    c->p++; /* '[' */
    skip_ws(c);
    if (c->p < c->end && *c->p == ']') {
        c->p++;
        return true;
    }
    while (c->p < c->end) {
        if (!skip_json_value(c, depth + 1)) {
            return false;
        }
        skip_ws(c);
        if (c->p >= c->end) {
            return false;
        }
        if (*c->p == ']') {
            c->p++;
            return true;
        }
        if (*c->p != ',') {
            return false;
        }
        c->p++;
    }
    return false;
}

static bool skip_json_object(JsonCursor *c, int depth) {
    if (depth > 8) {
        return false;
    }
    c->p++; /* '{' */
    skip_ws(c);
    if (c->p < c->end && *c->p == '}') {
        c->p++;
        return true;
    }
    while (c->p < c->end) {
        if (!parse_json_string(c, NULL, 0U)) {
            return false;
        }
        skip_ws(c);
        if (c->p >= c->end || *c->p != ':') {
            return false;
        }
        c->p++;
        if (!skip_json_value(c, depth + 1)) {
            return false;
        }
        skip_ws(c);
        if (c->p >= c->end) {
            return false;
        }
        if (*c->p == '}') {
            c->p++;
            return true;
        }
        if (*c->p != ',') {
            return false;
        }
        c->p++;
    }
    return false;
}

static bool skip_json_value(JsonCursor *c, int depth) {
    skip_ws(c);
    if (c->p >= c->end) {
        return false;
    }
    char ch = *c->p;
    if (ch == '"') {
        return parse_json_string(c, NULL, 0U);
    }
    if (ch == '{') {
        return skip_json_object(c, depth);
    }
    if (ch == '[') {
        return skip_json_array(c, depth);
    }
    if (ch == 't' || ch == 'f') {
        return parse_json_bool(c, NULL);
    }
    if ((size_t)(c->end - c->p) >= 4U && memcmp(c->p, "null", 4U) == 0) {
        c->p += 4U;
        return true;
    }
    return parse_json_number(c, NULL, NULL);
}

static bool parse_args_object(JsonCursor *c, ProtocolArgs *args) {
    skip_ws(c);
    if (c->p >= c->end || *c->p != '{') {
        return false;
    }
    c->p++;
    skip_ws(c);
    if (c->p < c->end && *c->p == '}') {
        c->p++;
        return true;
    }

    while (c->p < c->end) {
        char key[32] = {0};
        if (!parse_json_string(c, key, sizeof(key))) {
            return false;
        }
        skip_ws(c);
        if (c->p >= c->end || *c->p != ':') {
            return false;
        }
        c->p++;
        skip_ws(c);

        if (strcmp(key, "mode") == 0) {
            if (!parse_json_string(c, args->mode, sizeof(args->mode))) return false;
        } else if (strcmp(key, "model_id") == 0) {
            if (!parse_json_string(c, args->model_id, sizeof(args->model_id))) return false;
        } else if (strcmp(key, "design_id") == 0) {
            if (!parse_json_string(c, args->design_id, sizeof(args->design_id))) return false;
        } else if (strcmp(key, "config_id") == 0) {
            if (!parse_json_string(c, args->config_id, sizeof(args->config_id))) return false;
        } else if (strcmp(key, "checklist_ok") == 0) {
            if (!parse_json_bool(c, &args->checklist_ok)) return false;
            args->has_checklist_ok = true;
        } else if (strcmp(key, "enable") == 0) {
            if (!parse_json_bool(c, &args->enable)) return false;
            args->has_enable = true;
        } else if (strcmp(key, "pi_baseline") == 0) {
            if (!parse_json_bool(c, &args->pi_baseline)) return false;
            args->has_pi_baseline = true;
        } else {
            double num = 0.0;
            bool is_int = false;
            if (c->p < c->end && (*c->p == '-' || isdigit((unsigned char)*c->p))) {
                if (!parse_json_number(c, &num, &is_int)) {
                    return false;
                }
                if (strcmp(key, "duty") == 0) {
                    args->duty = num;
                    args->has_duty = true;
                } else if (strcmp(key, "rpm") == 0) {
                    args->rpm = num;
                    args->has_rpm = true;
                } else if (strcmp(key, "ppr") == 0) {
                    if (!is_int || num <= 0.0 || num > 1000000.0) return false;
                    args->ppr = (uint32_t)num;
                    args->has_ppr = true;
                } else if (strcmp(key, "overshoot_pct") == 0) {
                    args->overshoot_pct = num;
                    args->has_overshoot_pct = true;
                } else if (strcmp(key, "settling_s") == 0) {
                    args->settling_s = num;
                    args->has_settling_s = true;
                } else if (strcmp(key, "ts_s") == 0) {
                    args->ts_s = num;
                    args->has_ts_s = true;
                } else if (strcmp(key, "kp") == 0) {
                    args->kp = num;
                    args->has_kp = true;
                } else if (strcmp(key, "ki") == 0) {
                    args->ki = num;
                    args->has_ki = true;
                } else if (strcmp(key, "kd") == 0) {
                    args->kd = num;
                    args->has_kd = true;
                } else if (strcmp(key, "tf") == 0) {
                    args->tf = num;
                    args->has_tf = true;
                } else if (strcmp(key, "kaw") == 0) {
                    args->kaw = num;
                    args->has_kaw = true;
                } else if (strcmp(key, "duration_s") == 0) {
                    args->duration_s = num;
                    args->has_duration_s = true;
                } else if (strcmp(key, "u0") == 0) {
                    args->u0 = num;
                    args->has_u0 = true;
                } else if (strcmp(key, "u1") == 0) {
                    args->u1 = num;
                    args->has_u1 = true;
                } else if (strcmp(key, "max_rpm") == 0) {
                    args->max_rpm = num;
                    args->has_max_rpm = true;
                } else if (strcmp(key, "max_duty") == 0) {
                    args->max_duty = num;
                    args->has_max_duty = true;
                } else if (strcmp(key, "candidate_index") == 0) {
                    if (!is_int || num < 0.0) return false;
                    args->candidate_index = (uint32_t)num;
                    args->has_candidate_index = true;
                } else if (strcmp(key, "job_id") == 0) {
                    if (!is_int || num < 0.0) return false;
                    args->job_id = (uint32_t)num;
                    args->has_job_id = true;
                } else if (strcmp(key, "chunk_index") == 0) {
                    if (!is_int || num < 0.0) return false;
                    args->chunk_index = (uint32_t)num;
                    args->has_chunk_index = true;
                }
            } else if (!skip_json_value(c, 1)) {
                return false;
            }
        }

        skip_ws(c);
        if (c->p >= c->end) {
            return false;
        }
        if (*c->p == '}') {
            c->p++;
            return true;
        }
        if (*c->p != ',') {
            return false;
        }
        c->p++;
    }
    return false;
}

static ProtocolCmdType map_cmd_name(const char *name) {
    if (strcmp(name, "STATUS") == 0) return CMD_STATUS;
    if (strcmp(name, "STOP") == 0) return CMD_STOP;
    if (strcmp(name, "ESTOP") == 0) return CMD_ESTOP;
    if (strcmp(name, "RESET_FAULT") == 0) return CMD_RESET_FAULT;
    if (strcmp(name, "ARM") == 0) return CMD_ARM;
    if (strcmp(name, "START") == 0) return CMD_START;
    if (strcmp(name, "MODE") == 0) return CMD_MODE;
    if (strcmp(name, "SET_DUTY") == 0) return CMD_SET_DUTY;
    if (strcmp(name, "SET_RPM") == 0) return CMD_SET_RPM;
    if (strcmp(name, "SET_PPR") == 0) return CMD_SET_PPR;
    if (strcmp(name, "SET_LIMITS") == 0) return CMD_SET_LIMITS;
    if (strcmp(name, "SET_PID") == 0) return CMD_SET_PID;
    if (strcmp(name, "IDENTIFY_START") == 0) return CMD_IDENTIFY_START;
    if (strcmp(name, "IDENTIFY_STOP") == 0) return CMD_IDENTIFY_STOP;
    if (strcmp(name, "FIT_MODEL") == 0) return CMD_FIT_MODEL;
    if (strcmp(name, "DESIGN_LR") == 0) return CMD_DESIGN_LR;
    if (strcmp(name, "SELECT_CANDIDATE") == 0) return CMD_SELECT_CANDIDATE;
    if (strcmp(name, "DISCRETIZE_TUSTIN") == 0) return CMD_DISCRETIZE_TUSTIN;
    if (strcmp(name, "SIMULATE") == 0) return CMD_SIMULATE;
    if (strcmp(name, "APPLY_DESIGN") == 0) return CMD_APPLY_DESIGN;
    if (strcmp(name, "CANCEL_JOB") == 0) return CMD_CANCEL_JOB;
    if (strcmp(name, "GET_RESULT") == 0) return CMD_GET_RESULT;
    if (strcmp(name, "DISTURBANCE") == 0) return CMD_DISTURBANCE;
    if (strcmp(name, "HEARTBEAT") == 0) return CMD_HEARTBEAT;
    if (strcmp(name, "TELEMETRY") == 0) return CMD_TELEMETRY;
    return CMD_INVALID;
}

const char *protocol_cmd_name(ProtocolCmdType cmd) {
    switch (cmd) {
        case CMD_STATUS: return "STATUS";
        case CMD_STOP: return "STOP";
        case CMD_ESTOP: return "ESTOP";
        case CMD_RESET_FAULT: return "RESET_FAULT";
        case CMD_ARM: return "ARM";
        case CMD_START: return "START";
        case CMD_MODE: return "MODE";
        case CMD_SET_DUTY: return "SET_DUTY";
        case CMD_SET_RPM: return "SET_RPM";
        case CMD_SET_PPR: return "SET_PPR";
        case CMD_SET_LIMITS: return "SET_LIMITS";
        case CMD_SET_PID: return "SET_PID";
        case CMD_IDENTIFY_START: return "IDENTIFY_START";
        case CMD_IDENTIFY_STOP: return "IDENTIFY_STOP";
        case CMD_FIT_MODEL: return "FIT_MODEL";
        case CMD_DESIGN_LR: return "DESIGN_LR";
        case CMD_SELECT_CANDIDATE: return "SELECT_CANDIDATE";
        case CMD_DISCRETIZE_TUSTIN: return "DISCRETIZE_TUSTIN";
        case CMD_SIMULATE: return "SIMULATE";
        case CMD_APPLY_DESIGN: return "APPLY_DESIGN";
        case CMD_CANCEL_JOB: return "CANCEL_JOB";
        case CMD_GET_RESULT: return "GET_RESULT";
        case CMD_DISTURBANCE: return "DISTURBANCE";
        case CMD_HEARTBEAT: return "HEARTBEAT";
        case CMD_TELEMETRY: return "TELEMETRY";
        default: return "INVALID";
    }
}

bool protocol_parse_command_line(const char *line, size_t len, ProtocolCommand *out) {
    if (out == NULL) {
        return false;
    }
    *out = (ProtocolCommand){0};
    if (line == NULL || len == 0U || len > PROTOCOL_MAX_FRAME_BYTES) {
        return false;
    }

    JsonCursor cur = {.p = line, .end = line + len};
    skip_ws(&cur);
    if (cur.p >= cur.end || *cur.p != '{') {
        return false;
    }
    cur.p++;
    skip_ws(&cur);
    if (cur.p < cur.end && *cur.p == '}') {
        return false;
    }

    bool has_v = false;
    bool has_id = false;
    bool has_cmd = false;

    while (cur.p < cur.end) {
        char key[24] = {0};
        if (!parse_json_string(&cur, key, sizeof(key))) {
            return false;
        }
        skip_ws(&cur);
        if (cur.p >= cur.end || *cur.p != ':') {
            return false;
        }
        cur.p++;
        skip_ws(&cur);

        if (strcmp(key, "v") == 0) {
            double v = 0.0;
            bool is_int = false;
            if (!parse_json_number(&cur, &v, &is_int) || !is_int || v != (double)PROTOCOL_VERSION) {
                return false;
            }
            out->version = PROTOCOL_VERSION;
            has_v = true;
        } else if (strcmp(key, "id") == 0) {
            double id_val = 0.0;
            bool is_int = false;
            if (!parse_json_number(&cur, &id_val, &is_int) || !is_int ||
                id_val < 0.0 || id_val > (double)UINT32_MAX) {
                return false;
            }
            out->id = (uint32_t)id_val;
            has_id = true;
        } else if (strcmp(key, "cmd") == 0) {
            if (!parse_json_string(&cur, out->cmd_name, sizeof(out->cmd_name))) {
                return false;
            }
            if (out->cmd_name[0] == '\0') {
                return false;
            }
            out->cmd = map_cmd_name(out->cmd_name);
            has_cmd = true;
        } else if (strcmp(key, "args") == 0) {
            if (!parse_args_object(&cur, &out->args)) {
                return false;
            }
        } else {
            if (!skip_json_value(&cur, 0)) {
                return false;
            }
        }

        skip_ws(&cur);
        if (cur.p >= cur.end) {
            return false;
        }
        if (*cur.p == '}') {
            cur.p++;
            break;
        }
        if (*cur.p != ',') {
            return false;
        }
        cur.p++;
    }

    skip_ws(&cur);
    if (cur.p != cur.end) {
        return false;
    }
    if (!has_v || !has_id || !has_cmd || out->cmd == CMD_INVALID) {
        return false;
    }

    out->valid = true;
    return true;
}

static int finalize_frame(int written, size_t cap) {
    if (written < 0 || (size_t)written >= cap || (size_t)written > PROTOCOL_MAX_FRAME_BYTES) {
        return -1;
    }
    return written;
}

int protocol_format_ack(char *buf,
                        size_t cap,
                        uint32_t id,
                        const char *cmd,
                        const char *detail) {
    if (buf == NULL || cap == 0U || cmd == NULL) {
        return -1;
    }
    int n = snprintf(buf, cap,
                     "{\"v\":1,\"id\":%lu,\"type\":\"ACK\",\"cmd\":\"%s\",\"detail\":\"%s\"}\n",
                     (unsigned long)id, cmd, detail != NULL ? detail : "ok");
    return finalize_frame(n, cap);
}

int protocol_format_error(char *buf,
                          size_t cap,
                          uint32_t id,
                          const char *code,
                          const char *message) {
    if (buf == NULL || cap == 0U) {
        return -1;
    }
    int n = snprintf(buf, cap,
                     "{\"v\":1,\"id\":%lu,\"type\":\"ERR\",\"code\":\"%s\",\"message\":\"%s\"}\n",
                     (unsigned long)id,
                     code != NULL ? code : "ERR",
                     message != NULL ? message : "erro");
    return finalize_frame(n, cap);
}

static const char *u64_to_str(uint64_t value, char out[21]) {
    size_t idx = 20U;
    out[idx] = '\0';
    do {
        idx--;
        out[idx] = (char)('0' + (value % 10ULL));
        value /= 10ULL;
    } while (value != 0ULL);
    return &out[idx];
}

int protocol_format_status(char *buf,
                           size_t cap,
                           uint32_t id,
                           const SafetyContext *safety,
                           uint64_t t_us,
                           uint32_t ppr,
                           const char *model_id,
                           const char *design_id,
                           uint32_t dropped) {
    if (buf == NULL || cap == 0U || safety == NULL) {
        return -1;
    }
    char t_us_buf[21];
    int n = snprintf(
        buf, cap,
        "{\"v\":1,\"id\":%lu,\"type\":\"STATUS\",\"t_us\":%s,"
        "\"state\":\"%s\",\"mode\":\"%s\",\"armed\":%s,\"fault\":%lu,"
        "\"ppr\":%lu,\"config_id\":\"%s\",\"model_id\":\"%s\",\"design_id\":\"%s\","
        "\"max_rpm\":%.1f,\"max_duty\":%.3f,\"dropped\":%lu}\n",
        (unsigned long)id,
        u64_to_str(t_us, t_us_buf),
        safety_state_name(safety->state),
        safety_mode_name(safety->target_mode),
        safety->armed ? "true" : "false",
        (unsigned long)safety->fault_mask,
        (unsigned long)ppr,
        safety->active_config_id,
        model_id != NULL ? model_id : "",
        design_id != NULL ? design_id : "",
        (double)safety->limits.max_rpm,
        (double)safety->limits.max_duty,
        (unsigned long)dropped);
    return finalize_frame(n, cap);
}

int protocol_format_job_progress(char *buf,
                                 size_t cap,
                                 uint32_t job_id,
                                 uint8_t pct,
                                 const char *stage) {
    if (buf == NULL || cap == 0U) {
        return -1;
    }
    int n = snprintf(
        buf, cap,
        "{\"v\":1,\"type\":\"JOB_PROGRESS\",\"job_id\":%lu,\"progress_pct\":%u,\"stage\":\"%s\"}\n",
        (unsigned long)job_id,
        (unsigned int)pct,
        stage != NULL ? stage : "executando");
    return finalize_frame(n, cap);
}

int protocol_format_job_result(char *buf,
                               size_t cap,
                               uint32_t job_id,
                               const char *origin,
                               const char *unit,
                               uint32_t chunk_index,
                               uint32_t total_chunks,
                               const char *payload_json) {
    if (buf == NULL || cap == 0U || payload_json == NULL) {
        return -1;
    }
    int n = snprintf(
        buf, cap,
        "{\"v\":1,\"type\":\"JOB_RESULT\",\"job_id\":%lu,\"origin\":\"%s\","
        "\"unit\":\"%s\",\"chunk_index\":%lu,\"total_chunks\":%lu,\"data\":%s}\n",
        (unsigned long)job_id,
        origin != NULL ? origin : "REAL",
        unit != NULL ? unit : "",
        (unsigned long)chunk_index,
        (unsigned long)total_chunks,
        payload_json);
    return finalize_frame(n, cap);
}

int protocol_format_job_error(char *buf,
                              size_t cap,
                              uint32_t job_id,
                              const char *code,
                              const char *message) {
    if (buf == NULL || cap == 0U) {
        return -1;
    }
    int n = snprintf(
        buf, cap,
        "{\"v\":1,\"type\":\"JOB_ERROR\",\"job_id\":%lu,\"code\":\"%s\",\"message\":\"%s\"}\n",
        (unsigned long)job_id,
        code != NULL ? code : "JOB_FAILED",
        message != NULL ? message : "falha na tarefa");
    return finalize_frame(n, cap);
}

int protocol_format_telemetry(char *buf, size_t cap, const TelemetrySample *s) {
    if (buf == NULL || cap == 0U || s == NULL) {
        return -1;
    }
    char t_us_buf[21];
    int n = snprintf(
        buf, cap,
        "{\"v\":1,\"type\":\"TELEMETRY\",\"session_id\":%lu,\"seq\":%lu,\"t_us\":%s,"
        "\"mode\":\"%s\",\"state\":\"%s\",\"r_rpm\":%.2f,\"rpm_raw\":%.2f,"
        "\"rpm_filtered\":%.2f,\"rpm_valid\":%s,\"pulse_age_us\":%lu,\"pulse_count\":%lu,"
        "\"duty_command\":%.4f,\"duty_applied\":%.4f,\"disturbance\":%.4f,"
        "\"error\":%.2f,\"p\":%.4f,\"i\":%.4f,\"d\":%.4f,\"saturation\":%s,"
        "\"config_id\":\"%s\",\"fault\":%lu,\"dropped\":%lu}\n",
        (unsigned long)s->session_id,
        (unsigned long)s->seq,
        u64_to_str(s->t_us, t_us_buf),
        s->mode != NULL ? s->mode : "IDLE",
        s->state != NULL ? s->state : "IDLE",
        (double)s->r_rpm,
        (double)s->rpm_raw,
        (double)s->rpm_filtered,
        s->rpm_valid ? "true" : "false",
        (unsigned long)s->pulse_age_us,
        (unsigned long)s->pulse_count,
        (double)s->duty_command,
        (double)s->duty_applied,
        (double)s->disturbance,
        (double)s->error,
        (double)s->p,
        (double)s->i,
        (double)s->d,
        s->saturation ? "true" : "false",
        s->config_id != NULL ? s->config_id : "",
        (unsigned long)s->fault,
        (unsigned long)s->dropped);
    return finalize_frame(n, cap);
}

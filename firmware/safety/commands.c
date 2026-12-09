/*
 * Despacho dos comandos recebidos por USB CDC.
 * Cada comando confere estado, parâmetros e IDs antes de alterar o estado do experimento.
 */
#include "supervisor.h"
#include "board_config.h"

#include <math.h>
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

static void app_send_ack(ControllerApp *app, uint32_t id, const char *cmd, const char *detail) {
    int n = protocol_format_ack(app->tx_scratch, sizeof(app->tx_scratch), id, cmd, detail);
    app_emit_line(app, n);
}

static void app_send_err(ControllerApp *app, uint32_t id, const char *code, const char *msg) {
    int n = protocol_format_error(app->tx_scratch, sizeof(app->tx_scratch), id, code, msg);
    app_emit_line(app, n);
}

static bool parse_mode_str(const char *s, SafetyMode *out_mode) {
    if (strcmp(s, "IDLE") == 0) { *out_mode = MODE_IDLE; return true; }
    if (strcmp(s, "MANUAL") == 0) { *out_mode = MODE_MANUAL; return true; }
    if (strcmp(s, "IDENTIFICATION") == 0) { *out_mode = MODE_IDENTIFICATION; return true; }
    if (strcmp(s, "DESIGN") == 0) { *out_mode = MODE_DESIGN; return true; }
    if (strcmp(s, "PID") == 0) { *out_mode = MODE_PID; return true; }
    return false;
}

void app_process_rx_line(ControllerApp *app, const char *line, size_t len) {
    if (app == NULL) {
        return;
    }

    ProtocolCommand cmd;
    if (!protocol_parse_command_line(line, len, &cmd)) {
        app_send_err(app, 0U, "INVALID_FRAME", "Comando JSON malformado ou nao suportado");
        return;
    }

    uint64_t now_us = app_now_us(app);

    switch (cmd.cmd) {
        case CMD_STATUS: {
            int n = protocol_format_status(app->tx_scratch,
                                           sizeof(app->tx_scratch),
                                           cmd.id,
                                           &app->safety,
                                           now_us,
                                           app->enc_cfg.ppr,
                                           app->active_model_id,
                                           app->active_design_id,
                                           app->dropped);
            app_emit_line(app, n);
            break;
        }
        case CMD_ESTOP:
            app->job.cancel_requested = true;
            app->manual_duty = 0.0f;
            safety_estop(&app->safety);
            app_force_safe_hw(app);
            app_send_ack(app, cmd.id, "ESTOP", "falha travada");
            break;
        case CMD_STOP:
            app->job.cancel_requested = true;
            app->manual_duty = 0.0f;
            app->id_recording = false;
            app->disturbance_duty = 0.0f;
            app->disturbance_end_us = 0ULL;
            safety_stop(&app->safety);
            app_force_safe_hw(app);
            app_send_ack(app, cmd.id, "STOP", "parado");
            break;
        case CMD_RESET_FAULT:
            if (safety_reset_fault(&app->safety, now_us)) {
                app_send_ack(app, cmd.id, "RESET_FAULT", "ocioso");
            } else {
                app_send_err(app, cmd.id, "INVALID_STATE", "Sistema nao esta em estado FAULT");
            }
            break;
        case CMD_HEARTBEAT:
            safety_heartbeat(&app->safety, now_us);
            app_send_ack(app, cmd.id, "HEARTBEAT", "ok");
            break;
        case CMD_TELEMETRY:
            if (cmd.args.has_enable) {
                app->telemetry_enabled = cmd.args.enable;
            }
            app_send_ack(app, cmd.id, "TELEMETRY", app->telemetry_enabled ? "habilitada" : "desabilitada");
            break;
        case CMD_MODE: {
            SafetyMode mode;
            if (!parse_mode_str(cmd.args.mode, &mode) || !safety_set_mode(&app->safety, mode)) {
                app_send_err(app, cmd.id, "MODE_REJECTED", "Troca de modo exige estado IDLE e modo valido");
            } else {
                app_send_ack(app, cmd.id, "MODE", safety_mode_name(mode));
            }
            break;
        }
        case CMD_ARM:
            if (cmd.args.has_checklist_ok) {
                (void)safety_set_checklist(&app->safety, cmd.args.checklist_ok);
            }
            if (app->safety.target_mode == MODE_PID && !app->has_applied_design) {
                app_send_err(app, cmd.id, "ARM_REJECTED", "PID exige APPLY_DESIGN valido");
            } else if (safety_arm(&app->safety)) {
                app_send_ack(app, cmd.id, "ARM", "armado");
            } else {
                app_send_err(app, cmd.id, "ARM_REJECTED", "Exige checklist concluido, estado IDLE e modo valido");
            }
            break;
        case CMD_START:
            /* A máquina de estados exige checklist, ARM e heartbeat recente. */
            if (safety_start(&app->safety, now_us)) {
                app->control_last_start_us = 0ULL;
                app->control_max_duration_us = 0U;
                app->control_max_jitter_us = 0U;
                app_send_ack(app, cmd.id, "START", safety_state_name(app->safety.state));
            } else {
                app_send_err(app, cmd.id, "START_REJECTED", "Exige IDLE armado e HEARTBEAT recente");
            }
            break;
        case CMD_SET_DUTY:
            if (!((app->safety.state == SAFETY_IDLE &&
                   (app->safety.target_mode == MODE_MANUAL ||
                    app->safety.target_mode == MODE_IDENTIFICATION)) ||
                  app->safety.state == SAFETY_MANUAL ||
                  app->safety.state == SAFETY_IDENTIFICATION) ||
                !cmd.args.has_duty || !isfinite(cmd.args.duty) ||
                cmd.args.duty < 0.0 || cmd.args.duty > (double)app->safety.limits.max_duty) {
                app_send_err(app, cmd.id, "INVALID_DUTY", "Duty fora da faixa permitida");
            } else {
                if (app->id_recording && app->safety.state == SAFETY_IDENTIFICATION &&
                    app->id_step_time_s <= 0.0 &&
                    fabs(cmd.args.duty - app->id_u1) < 1e-4) {
                    if (app->id_sample_count < 8U ||
                        fabs((double)app->manual_duty - app->id_u0) >= 1e-4) {
                        app_send_err(app, cmd.id, "BASELINE_SHORT", "Estabilize no patamar inicial antes do degrau");
                        break;
                    }
                    app->id_step_time_s = (double)(now_us - app->id_start_us) * 1e-6;
                }
                app->manual_duty = (float)cmd.args.duty;
                app_send_ack(app, cmd.id, "SET_DUTY", "atualizado");
            }
            break;
        case CMD_SET_RPM:
            if (!cmd.args.has_rpm || !isfinite(cmd.args.rpm) ||
                cmd.args.rpm < 0.0 || cmd.args.rpm > (double)app->safety.limits.max_rpm) {
                app_send_err(app, cmd.id, "INVALID_RPM", "Referencia de RPM fora da faixa permitida");
            } else {
                app->target_rpm = (float)cmd.args.rpm;
                app_send_ack(app, cmd.id, "SET_RPM", "atualizado");
            }
            break;
        case CMD_SET_PPR:
            if (!safety_is_idle(&app->safety) || !cmd.args.has_ppr || cmd.args.ppr == 0U) {
                app_send_err(app, cmd.id, "PPR_REJECTED", "SET_PPR exige estado IDLE e ppr > 0");
            } else {
                bool changed = app->enc_cfg.ppr != cmd.args.ppr;
                app->enc_cfg.ppr = cmd.args.ppr;
                if (changed) {
                    encoder_init(&app->enc_state);
                    app->active_model.valid = false;
                    app->model_validated = false;
                    app->has_selected_candidate = false;
                    app->active_tustin.valid = false;
                    app->has_applied_design = false;
                }
                app_send_ack(app, cmd.id, "SET_PPR", "atualizado");
            }
            break;
        case CMD_SET_LIMITS: {
            SafetyLimits lim = app->safety.limits;
            if (cmd.args.has_max_rpm) lim.max_rpm = (float)cmd.args.max_rpm;
            if (cmd.args.has_max_duty) lim.max_duty = (float)cmd.args.max_duty;
            if (!safety_set_limits(&app->safety, &lim)) {
                app_send_err(app, cmd.id, "LIMITS_REJECTED", "SET_LIMITS exige estado IDLE e faixas validas");
            } else {
                app->has_applied_design = false;
                app_send_ack(app, cmd.id, "SET_LIMITS", "atualizado");
            }
            break;
        }
        case CMD_IDENTIFY_START:
            if (app->safety.state != SAFETY_IDENTIFICATION ||
                !cmd.args.has_u0 || !cmd.args.has_u1 ||
                !isfinite(cmd.args.u0) || !isfinite(cmd.args.u1) ||
                cmd.args.u0 < 0.0 || cmd.args.u1 < 0.0 ||
                cmd.args.u0 > app->safety.limits.max_duty ||
                cmd.args.u1 > app->safety.limits.max_duty ||
                fabs(cmd.args.u1 - cmd.args.u0) < 0.01 ||
                fabs(cmd.args.u0 - app->manual_duty) > 1e-4) {
                app_send_err(app, cmd.id, "INVALID_STATE", "Exige modo IDENTIFICATION em execucao");
            } else {
                app->id_sample_count = 0U;
                app->identification_generation++;
                app->id_start_us = now_us;
                app->id_u0 = cmd.args.has_u0 ? cmd.args.u0 : (double)app->manual_duty;
                app->id_u1 = cmd.args.has_u1 ? cmd.args.u1 : (double)app->manual_duty;
                app->id_step_time_s = 0.0;
                app->id_recording = true;
                app_send_ack(app, cmd.id, "IDENTIFY_START", "gravando");
            }
            break;
        case CMD_IDENTIFY_STOP:
            app->id_recording = false;
            app_send_ack(app, cmd.id, "IDENTIFY_STOP", "parado");
            break;
        case CMD_FIT_MODEL:
            if (safety_is_motor_allowed(&app->safety) || app->id_sample_count < 8U) {
                app_send_err(app, cmd.id, "FIT_REJECTED", "Exige motor desabilitado e ao menos 8 amostras");
            } else {
                app->job_counter++;
                app->job.job_id = app->job_counter;
                app->job.type = JOB_FIT_MODEL;
                app->job.pending = true;
                app->job.has_result = false;
                app->job.cancel_requested = false;
                app->job.req_step_time_s = app->id_step_time_s;
                app_send_ack(app, cmd.id, "FIT_MODEL", "enfileirado");
            }
            break;
        case CMD_VALIDATE_MODEL: {
            /* A geração diferente impede validar novamente a própria curva de ajuste. */
            if (safety_is_motor_allowed(&app->safety) || !app->active_model.valid ||
                app->id_sample_count < 8U || app->id_step_time_s <= 0.0 ||
                app->identification_generation == app->fit_generation ||
                app->id_samples[app->id_sample_count - 1U].t_s - app->id_step_time_s <
                    5.0 * app->active_model.tau_s ||
                (cmd.args.model_id[0] != '\0' &&
                 strcmp(cmd.args.model_id, app->active_model_id) != 0)) {
                app_send_err(app, cmd.id, "VALIDATION_REJECTED",
                             "Exige curva separada e model_id atual com motor parado");
                break;
            }
            IdMetrics metrics = {0};
            FopdtModel prediction = app->active_model;
            /* O ganho e a dinâmica vêm do ajuste; o ponto de operação vem da nova curva. */
            prediction.u0 = app->id_u0;
            prediction.u1 = app->id_u1;
            double baseline = 0.0;
            size_t baseline_count = 0U;
            for (size_t i = 0U; i < app->id_sample_count; i++) {
                if (app->id_samples[i].t_s >= app->id_step_time_s) break;
                baseline += app->id_samples[i].y;
                baseline_count++;
            }
            if (baseline_count < 8U) {
                app_send_err(app, cmd.id, "VALIDATION_REJECTED", "Patamar inicial insuficiente");
                break;
            }
            prediction.y0 = baseline / (double)baseline_count;
            prediction.yf = prediction.y0 + prediction.k_gain * (prediction.u1 - prediction.u0);
            if (!id_compute_input_prediction_metrics(app->id_samples, app->id_sample_count,
                                               &prediction, app->id_step_time_s,
                                               &metrics)) {
                app_send_err(app, cmd.id, "VALIDATION_FAILED", "Curva de validacao invalida");
                break;
            }
            double scale = fabs(prediction.yf - prediction.y0);
            double tolerance = fmax(25.0, scale * 0.10);
            /* Critério explícito e conservador para liberar o projeto do controlador. */
            app->model_validated = metrics.rmse <= tolerance && fabs(metrics.bias) <= tolerance;
            if (!app->model_validated) {
                app_send_err(app, cmd.id, "MODEL_REJECTED", "Erro de validacao acima de 10% ou 25 RPM");
                break;
            }
            app_send_ack(app, cmd.id, "VALIDATE_MODEL", "validado");
            char payload[256];
            (void)snprintf(payload, sizeof(payload),
                           "{\"model_id\":\"%s\",\"validation\":true,\"rmse\":%.4f,"
                           "\"mae\":%.4f,\"bias\":%.4f,\"samples\":%lu}",
                           app->active_model_id, metrics.rmse, metrics.mae,
                           metrics.bias, (unsigned long)app->id_sample_count);
            int n = protocol_format_job_result(app->tx_scratch, sizeof(app->tx_scratch),
                                               0U, "REAL", "RPM", 0U, 1U, payload);
            app_emit_line(app, n);
            break;
        }
        case CMD_DESIGN_LR:
            if (app->safety.state != SAFETY_DESIGN || !app->model_validated ||
                cmd.args.model_id[0] == '\0' ||
                strcmp(cmd.args.model_id, app->active_model_id) != 0) {
                app_send_err(app, cmd.id, "DESIGN_REJECTED", "Exige modelo validado e motor desabilitado");
            } else {
                app->job_counter++;
                app->job.job_id = app->job_counter;
                app->job.type = JOB_DESIGN_LR;
                app->job.pending = true;
                app->job.has_result = false;
                app->job.cancel_requested = false;
                app->job.req_overshoot_pct = cmd.args.has_overshoot_pct ? cmd.args.overshoot_pct : 10.0;
                app->job.req_settling_s = cmd.args.has_settling_s ? cmd.args.settling_s : 1.5;
                app_send_ack(app, cmd.id, "DESIGN_LR", "enfileirado");
            }
            break;
        case CMD_SELECT_CANDIDATE:
            if (app->safety.state != SAFETY_DESIGN ||
                cmd.args.design_id[0] == '\0' ||
                strcmp(cmd.args.design_id, app->active_design_id) != 0 ||
                !app->active_lr.has_valid_solution || !cmd.args.has_candidate_index ||
                cmd.args.candidate_index >= app->active_lr.candidate_count ||
                !app->active_lr.candidates[cmd.args.candidate_index].valid) {
                app_send_err(app, cmd.id, "CANDIDATE_INVALID", "Indice de candidato invalido");
            } else {
                app->selected_candidate = app->active_lr.candidates[cmd.args.candidate_index];
                app->has_selected_candidate = true;
                app->active_tustin = (TustinCoeffs){0};
                app->has_applied_design = false;
                app_send_ack(app, cmd.id, "SELECT_CANDIDATE", "selecionado");
                char payload[256];
                (void)snprintf(payload, sizeof(payload),
                               "{\"design_id\":\"%s\",\"candidate_index\":%lu,"
                               "\"kp\":%.6g,\"ki\":%.6g,\"kd\":%.6g,\"tf\":%.6g,\"kc\":%.6g}",
                               app->active_design_id, (unsigned long)cmd.args.candidate_index,
                               app->selected_candidate.kp, app->selected_candidate.ki,
                               app->selected_candidate.kd, app->selected_candidate.tf,
                               app->selected_candidate.kc);
                int n = protocol_format_job_result(app->tx_scratch, sizeof(app->tx_scratch),
                                                   0U, "CALCULADO", "ganhos", 0U, 1U, payload);
                app_emit_line(app, n);
            }
            break;
        case CMD_DISCRETIZE_TUSTIN: {
            if (app->safety.state != SAFETY_DESIGN || !app->has_selected_candidate ||
                cmd.args.design_id[0] == '\0' ||
                strcmp(cmd.args.design_id, app->active_design_id) != 0) {
                app_send_err(app, cmd.id, "TUSTIN_REJECTED", "Exige motor desabilitado e candidato selecionado");
                break;
            }
            double ts = cmd.args.has_ts_s ? cmd.args.ts_s : app->active_pid.ts;
            if (!isfinite(ts) || fabs(ts - (1.0 / (double)BOARD_CTRL_FREQ_HZ)) > 1e-6) {
                app_send_err(app, cmd.id, "TS_MISMATCH", "Ts deve corresponder ao periodo TIM6 de 20 ms");
                break;
            }
            TustinCoeffs c = {0};
            bool ok = (cmd.args.has_pi_baseline && cmd.args.pi_baseline)
                          ? tustin_compute_pi(app->selected_candidate.kp,
                                              app->selected_candidate.ki,
                                              ts,
                                              &c)
                          : tustin_compute_pid(app->selected_candidate.kp,
                                               app->selected_candidate.ki,
                                               app->selected_candidate.kd,
                                               app->selected_candidate.tf,
                                               ts,
                                               &c);
            if (!ok) {
                app_send_err(app, cmd.id, "TUSTIN_INVALID", "Parametros de Tustin invalidos");
            } else {
                app->active_tustin = c;
                app->use_pi_baseline = (cmd.args.has_pi_baseline && cmd.args.pi_baseline);
                app_send_ack(app, cmd.id, "DISCRETIZE_TUSTIN", "calculado");
                char payload[256];
                (void)snprintf(payload, sizeof(payload),
                               "{\"design_id\":\"%s\",\"ts_s\":%.9g,\"a1\":%.9g,\"a2\":%.9g,"
                               "\"b0\":%.9g,\"b1\":%.9g,\"b2\":%.9g}",
                               app->active_design_id, c.ts, c.a1, c.a2, c.b0, c.b1, c.b2);
                int n = protocol_format_job_result(app->tx_scratch, sizeof(app->tx_scratch),
                                                   0U, "CALCULADO", "coeficientes", 0U, 1U, payload);
                app_emit_line(app, n);
            }
            break;
        }
        case CMD_SIMULATE:
            if (app->safety.state != SAFETY_DESIGN || !app->has_selected_candidate ||
                cmd.args.design_id[0] == '\0' ||
                strcmp(cmd.args.design_id, app->active_design_id) != 0 ||
                !app->active_tustin.valid ||
                (cmd.args.has_rpm && (!isfinite(cmd.args.rpm) || cmd.args.rpm < 0.0 ||
                                      cmd.args.rpm > app->safety.limits.max_rpm)) ||
                (cmd.args.has_duration_s && (cmd.args.duration_s <= 0.0 || cmd.args.duration_s > 5.0))) {
                app_send_err(app, cmd.id, "SIM_REJECTED", "Exige motor desabilitado e controlador discretizado");
            } else {
                app->job_counter++;
                app->job.job_id = app->job_counter;
                app->job.type = JOB_SIMULATE;
                app->job.pending = true;
                app->job.has_result = false;
                app->job.cancel_requested = false;
                app->job.sim_cfg = (SimConfig){
                    .duration_s = cmd.args.has_duration_s ? cmd.args.duration_s : 3.0,
                    .step_time_s = 0.2,
                    .initial_ref_rpm = app->active_model.y0,
                    .step_ref_rpm = cmd.args.has_rpm ? cmd.args.rpm : (app->active_model.y0 + 300.0),
                    .dt_s = app->active_tustin.ts,
                };
                app_send_ack(app, cmd.id, "SIMULATE", "enfileirado");
            }
            break;
        case CMD_APPLY_DESIGN:
            /* Só aplica a configuração discretizada vinculada ao design_id atual. */
            if (!safety_is_idle(&app->safety) || !app->has_selected_candidate ||
                !app->active_tustin.valid || cmd.args.design_id[0] == '\0' ||
                strcmp(cmd.args.design_id, app->active_design_id) != 0 ||
                (cmd.args.has_kaw && (!isfinite(cmd.args.kaw) ||
                                      cmd.args.kaw < 0.0 || cmd.args.kaw > 100.0))) {
                app_send_err(app, cmd.id, "APPLY_REJECTED", "Exige IDLE, candidato selecionado e coeficientes Tustin");
            } else {
                PidParams np = {
                    .kp = app->selected_candidate.kp,
                    .ki = app->selected_candidate.ki,
                    .kd = app->use_pi_baseline ? 0.0 : app->selected_candidate.kd,
                    .tf = app->selected_candidate.tf,
                    .kaw = cmd.args.has_kaw ? cmd.args.kaw : 1.0,
                    .ts = app->active_tustin.ts,
                    .u_min = (double)app->safety.limits.min_duty,
                    .u_max = (double)app->safety.limits.max_duty,
                    .u_bias = 0.0,
                };
                if (!pid_params_valid(&np)) {
                    app_send_err(app, cmd.id, "APPLY_INVALID", "Parametros PID resultantes invalidos");
                } else {
                    app->active_pid = np;
                    app->has_applied_design = true;
                    app->safety.config_version++;
                    (void)snprintf(app->safety.active_config_id,
                                   sizeof(app->safety.active_config_id),
                                   "%.18s-v%lu",
                                   app->active_design_id,
                                   (unsigned long)app->safety.config_version);
                    app_send_ack(app, cmd.id, "APPLY_DESIGN", app->safety.active_config_id);
                }
            }
            break;
        case CMD_GET_RESULT:
            if (!app->job.has_result ||
                (cmd.args.has_job_id && cmd.args.job_id != app->job.job_id)) {
                app_send_err(app, cmd.id, "NO_RESULT", "Resultado solicitado indisponivel");
            } else if (cmd.args.has_chunk_index) {
                if (cmd.args.chunk_index >= app->job.chunk_count) {
                    app_send_err(app, cmd.id, "INVALID_CHUNK", "Indice de bloco fora do intervalo");
                } else {
                    int n = protocol_format_job_result(app->tx_scratch,
                                                       sizeof(app->tx_scratch),
                                                       app->job.job_id,
                                                       app->job.origin,
                                                       app->job.unit,
                                                       cmd.args.chunk_index,
                                                       app->job.chunk_count,
                                                       app->job.chunks[cmd.args.chunk_index]);
                    app_emit_line(app, n);
                }
            } else {
                app_replay_result(app);
            }
            break;
        case CMD_DISTURBANCE:
            if (!safety_is_motor_allowed(&app->safety) ||
                !cmd.args.has_duty || !cmd.args.has_duration_s ||
                !isfinite(cmd.args.duty) || !isfinite(cmd.args.duration_s) ||
                cmd.args.duration_s <= 0.0 || cmd.args.duration_s > 10.0 ||
                fabs(cmd.args.duty) > 0.25) {
                app_send_err(app, cmd.id, "DISTURBANCE_REJECTED", "Exige ensaio ativo e duty/duracao dentro dos limites");
            } else {
                app->disturbance_duty = (float)cmd.args.duty;
                app->disturbance_end_us = now_us + (uint64_t)(cmd.args.duration_s * 1000000.0);
                app_send_ack(app, cmd.id, "DISTURBANCE", "ativa");
            }
            break;
        default:
            app_send_err(app, cmd.id, "UNSUPPORTED", "Comando nao suportado");
            break;
    }
}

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
    };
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
    if (app->hal.watchdog_feed != NULL && app->safety.state != SAFETY_BOOT) {
        app->hal.watchdog_feed(app->hal.ctx);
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

static void emit_job_chunks(ControllerApp *app) {
    for (uint32_t idx = 0; idx < app->job.chunk_count; idx++) {
        int n = protocol_format_job_result(app->tx_scratch,
                                           sizeof(app->tx_scratch),
                                           app->job.job_id,
                                           app->job.origin,
                                           app->job.unit,
                                           idx,
                                           app->job.chunk_count,
                                           app->job.chunks[idx]);
        app_emit_line(app, n);
    }
}

bool app_math_step(ControllerApp *app) {
    if (app == NULL || !app->job.pending) {
        return false;
    }

    /* Enforce motor disabled during heavy math calculations */
    if (safety_is_motor_allowed(&app->safety)) {
        app->job.pending = false;
        int n = protocol_format_job_error(app->tx_scratch,
                                          sizeof(app->tx_scratch),
                                          app->job.job_id,
                                          "MOTOR_ACTIVE",
                                          "MathTask exige motor desabilitado");
        app_emit_line(app, n);
        return false;
    }

    if (app->job.cancel_requested) {
        app->job.pending = false;
        app->job.cancel_requested = false;
        int n = protocol_format_job_error(app->tx_scratch,
                                          sizeof(app->tx_scratch),
                                          app->job.job_id,
                                          "CANCELLED",
                                          "Tarefa cancelada");
        app_emit_line(app, n);
        return false;
    }

    int prog = protocol_format_job_progress(app->tx_scratch,
                                            sizeof(app->tx_scratch),
                                            app->job.job_id,
                                            50U,
                                            "calculando");
    app_emit_line(app, prog);

    if (app->job.type == JOB_FIT_MODEL) {
        IdFitOptions opts = {
            .step_time_s = app->job.req_step_time_s,
            .pre_window_s = 0.0,
            .steady_window_s = 0.0,
            .tau_min_s = 0.01,
            .tau_max_s = 20.0,
            .theta_max_s = 1.0,
            .max_iterations = 80U,
        };
        IdMetrics metrics = {0};
        FopdtModel fitted = {0};
        if (!id_fit_fopdt(app->id_samples,
                          app->id_sample_count,
                          &opts,
                          &fitted,
                          &metrics,
                          NULL)) {
            app->job.pending = false;
            int n = protocol_format_job_error(app->tx_scratch,
                                              sizeof(app->tx_scratch),
                                              app->job.job_id,
                                              "FIT_FAILED",
                                              "Ajuste de identificacao nao convergiu");
            app_emit_line(app, n);
            return false;
        }
        app->active_model = fitted;
        app->model_counter++;
        (void)snprintf(app->active_model_id,
                       sizeof(app->active_model_id),
                       "m%lu",
                       (unsigned long)app->model_counter);
        (void)snprintf(app->job.origin, sizeof(app->job.origin), "REAL");
        (void)snprintf(app->job.unit, sizeof(app->job.unit), "RPM/duty,s");
        app->job.chunk_count = 1U;
        (void)snprintf(app->job.chunks[0],
                       sizeof(app->job.chunks[0]),
                       "{\"model_id\":\"%s\",\"k\":%.6f,\"tau\":%.6f,\"theta\":%.6f,"
                       "\"rmse\":%.4f,\"mae\":%.4f,\"bias\":%.4f}",
                       app->active_model_id,
                       fitted.k_gain,
                       fitted.tau_s,
                       fitted.theta_s,
                       metrics.rmse,
                       metrics.mae,
                       metrics.bias);
        app->job.has_result = true;
        app->job.pending = false;
        emit_job_chunks(app);
        return true;
    }

    if (app->job.type == JOB_DESIGN_LR) {
        if (!app->active_model.valid) {
            app->job.pending = false;
            int n = protocol_format_job_error(app->tx_scratch,
                                              sizeof(app->tx_scratch),
                                              app->job.job_id,
                                              "NO_MODEL",
                                              "Modelo de planta valido exigido antes de DESIGN_LR");
            app_emit_line(app, n);
            return false;
        }
        if (!rl_design_pid(&app->active_model,
                           app->job.req_overshoot_pct,
                           app->job.req_settling_s,
                           1U,
                           &app->active_lr)) {
            app->job.pending = false;
            int n = protocol_format_job_error(app->tx_scratch,
                                              sizeof(app->tx_scratch),
                                              app->job.job_id,
                                              "LR_NO_SOLUTION",
                                              "Nenhum PID realizavel atende as metas do Lugar das Raizes");
            app_emit_line(app, n);
            return false;
        }
        app->design_counter++;
        (void)snprintf(app->active_design_id,
                       sizeof(app->active_design_id),
                       "d%lu",
                       (unsigned long)app->design_counter);
        app->selected_candidate = app->active_lr.candidates[app->active_lr.best_index];
        app->has_selected_candidate = true;
        app->active_tustin = (TustinCoeffs){0};
        app->has_applied_design = false;
        (void)snprintf(app->job.origin, sizeof(app->job.origin), "REAL");
        (void)snprintf(app->job.unit, sizeof(app->job.unit), "rad/s");
        app->job.chunk_count = 2U;
        (void)snprintf(app->job.chunks[0],
                       sizeof(app->job.chunks[0]),
                       "{\"design_id\":\"%s\",\"model_id\":\"%s\",\"candidate_index\":%zu,"
                       "\"kc\":%.6f,\"kp\":%.6f,\"ki\":%.6f,\"kd\":%.6f,\"tf\":%.6f,"
                       "\"sd\":[%.4f,%.4f]}",
                       app->active_design_id,
                       app->active_model_id,
                       app->active_lr.best_index,
                       app->selected_candidate.kc,
                       app->selected_candidate.kp,
                       app->selected_candidate.ki,
                       app->selected_candidate.kd,
                       app->selected_candidate.tf,
                       app->active_lr.sd.re,
                       app->active_lr.sd.im);
        (void)snprintf(app->job.chunks[1],
                       sizeof(app->job.chunks[1]),
                       "{\"candidates_total\":%zu,\"branches_points\":%zu,\"pade_order\":%u}",
                       app->active_lr.candidate_count,
                       app->active_lr.branch_count,
                       (unsigned int)app->active_lr.pade_order);
        app->job.has_result = true;
        app->job.pending = false;
        emit_job_chunks(app);
        return true;
    }

    if (app->job.type == JOB_SIMULATE) {
        if (!app->active_model.valid || !app->has_selected_candidate) {
            app->job.pending = false;
            int n = protocol_format_job_error(app->tx_scratch,
                                              sizeof(app->tx_scratch),
                                              app->job.job_id,
                                              "NO_DESIGN",
                                              "Modelo e projeto validos exigidos antes de SIMULATE");
            app_emit_line(app, n);
            return false;
        }
        PidParams sim_pid = {
            .kp = app->selected_candidate.kp,
            .ki = app->selected_candidate.ki,
            .kd = app->selected_candidate.kd,
            .tf = app->selected_candidate.tf,
            .kaw = 1.0,
            .ts = app->active_tustin.ts,
            .u_min = (double)app->safety.limits.min_duty,
            .u_max = (double)app->safety.limits.max_duty,
            .u_bias = 0.0,
        };
        if (!sim_run_closed_loop_discrete(&app->active_model, &sim_pid, &app->job.sim_cfg, &app->last_sim)) {
            app->job.pending = false;
            int n = protocol_format_job_error(app->tx_scratch,
                                              sizeof(app->tx_scratch),
                                              app->job.job_id,
                                              "SIM_FAILED",
                                              "Falha na simulacao discreta");
            app_emit_line(app, n);
            return false;
        }
        (void)snprintf(app->job.origin, sizeof(app->job.origin), "SIMULADO");
        (void)snprintf(app->job.unit, sizeof(app->job.unit), "RPM,s");
        app->job.chunk_count = 1U;
        (void)snprintf(app->job.chunks[0],
                       sizeof(app->job.chunks[0]),
                       "{\"points\":%zu,\"overshoot_pct\":%.3f,\"settling_s\":%.4f,"
                       "\"settled\":%s,\"iae\":%.4f,\"ise\":%.4f}",
                       app->last_sim.count,
                       app->last_sim.metrics.overshoot_pct,
                       app->last_sim.metrics.settling_time_2pct_s,
                       app->last_sim.metrics.settled ? "true" : "false",
                       app->last_sim.metrics.iae,
                       app->last_sim.metrics.ise);
        app->job.has_result = true;
        app->job.pending = false;
        emit_job_chunks(app);
        return true;
    }

    app->job.pending = false;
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
            safety_estop(&app->safety);
            app_force_safe_hw(app);
            app_send_ack(app, cmd.id, "ESTOP", "falha travada");
            break;
        case CMD_STOP:
            app->job.cancel_requested = true;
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
            if (safety_arm(&app->safety)) {
                app_send_ack(app, cmd.id, "ARM", "armado");
            } else {
                app_send_err(app, cmd.id, "ARM_REJECTED", "Exige checklist concluido, estado IDLE e modo valido");
            }
            break;
        case CMD_START:
            if (safety_start(&app->safety, now_us)) {
                app_send_ack(app, cmd.id, "START", safety_state_name(app->safety.state));
            } else {
                app_send_err(app, cmd.id, "START_REJECTED", "Sistema deve estar armado em IDLE");
            }
            break;
        case CMD_SET_DUTY:
            if (!cmd.args.has_duty || !isfinite(cmd.args.duty) ||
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
                app->enc_cfg.ppr = cmd.args.ppr;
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
                app_send_ack(app, cmd.id, "SET_LIMITS", "atualizado");
            }
            break;
        }
        case CMD_SET_PID: {
            if (!safety_is_idle(&app->safety) ||
                !cmd.args.has_kp || !cmd.args.has_ki || !cmd.args.has_kd) {
                app_send_err(app, cmd.id, "SET_PID_REJECTED", "SET_PID exige estado IDLE e kp/ki/kd");
            } else {
                PidParams np = app->active_pid;
                np.kp = cmd.args.kp;
                np.ki = cmd.args.ki;
                np.kd = cmd.args.kd;
                if (cmd.args.has_tf) np.tf = cmd.args.tf;
                if (cmd.args.has_kaw) np.kaw = cmd.args.kaw;
                if (cmd.args.has_ts_s) np.ts = cmd.args.ts_s;
                if (cmd.args.has_pi_baseline) app->use_pi_baseline = cmd.args.pi_baseline;
                if (!pid_params_valid(&np)) {
                    app_send_err(app, cmd.id, "INVALID_PID", "Parametros PID invalidos");
                } else {
                    app->active_pid = np;
                    app->safety.config_version++;
                    (void)snprintf(app->safety.active_config_id,
                                   sizeof(app->safety.active_config_id),
                                   "manual-v%lu",
                                   (unsigned long)app->safety.config_version);
                    app_send_ack(app, cmd.id, "SET_PID", "MANUAL");
                }
            }
            break;
        }
        case CMD_IDENTIFY_START:
            if (app->safety.state != SAFETY_IDENTIFICATION) {
                app_send_err(app, cmd.id, "INVALID_STATE", "Exige modo IDENTIFICATION em execucao");
            } else {
                app->id_sample_count = 0U;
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
                app->job.cancel_requested = false;
                app->job.req_step_time_s = app->id_step_time_s;
                app_send_ack(app, cmd.id, "FIT_MODEL", "enfileirado");
            }
            break;
        case CMD_DESIGN_LR:
            if (safety_is_motor_allowed(&app->safety)) {
                app_send_err(app, cmd.id, "DESIGN_REJECTED", "Motor deve estar desabilitado em DESIGN");
            } else {
                app->job_counter++;
                app->job.job_id = app->job_counter;
                app->job.type = JOB_DESIGN_LR;
                app->job.pending = true;
                app->job.cancel_requested = false;
                app->job.req_overshoot_pct = cmd.args.has_overshoot_pct ? cmd.args.overshoot_pct : 10.0;
                app->job.req_settling_s = cmd.args.has_settling_s ? cmd.args.settling_s : 1.5;
                app_send_ack(app, cmd.id, "DESIGN_LR", "enfileirado");
            }
            break;
        case CMD_SELECT_CANDIDATE:
            if (!app->active_lr.has_valid_solution || !cmd.args.has_candidate_index ||
                cmd.args.candidate_index >= app->active_lr.candidate_count ||
                !app->active_lr.candidates[cmd.args.candidate_index].valid) {
                app_send_err(app, cmd.id, "CANDIDATE_INVALID", "Indice de candidato invalido");
            } else {
                app->selected_candidate = app->active_lr.candidates[cmd.args.candidate_index];
                app->has_selected_candidate = true;
                app->active_tustin = (TustinCoeffs){0};
                app->has_applied_design = false;
                app_send_ack(app, cmd.id, "SELECT_CANDIDATE", "selecionado");
            }
            break;
        case CMD_DISCRETIZE_TUSTIN: {
            if (safety_is_motor_allowed(&app->safety) || !app->has_selected_candidate) {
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
            if (safety_is_motor_allowed(&app->safety) || !app->has_selected_candidate ||
                !app->active_tustin.valid) {
                app_send_err(app, cmd.id, "SIM_REJECTED", "Exige motor desabilitado e controlador discretizado");
            } else {
                app->job_counter++;
                app->job.job_id = app->job_counter;
                app->job.type = JOB_SIMULATE;
                app->job.pending = true;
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
            if (!safety_is_idle(&app->safety) || !app->has_selected_candidate || !app->active_tustin.valid) {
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
        case CMD_CANCEL_JOB:
            app->job.cancel_requested = true;
            app_send_ack(app, cmd.id, "CANCEL_JOB", "solicitado");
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
                emit_job_chunks(app);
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

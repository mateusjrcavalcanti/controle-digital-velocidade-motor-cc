/*
 * Jobs matemáticos executados com o motor desabilitado.
 * Os resultados são divididos em quadros recuperáveis e enviados conforme o espaço disponível no USB.
 */
#include "supervisor.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>

static void app_emit_line(ControllerApp *app, int len) {
    if (app == NULL || len <= 0 || app->hal.tx_line == NULL) return;
    if (!app->hal.tx_line(app->hal.ctx, app->tx_scratch, (size_t)len)) app->dropped++;
}

void app_replay_result(ControllerApp *app) {
    /* Reenvia desde o primeiro bloco; GET_RESULT também permite buscar um índice. */
    app->job.next_emit_chunk = 0U;
}

void app_result_tx_tick(ControllerApp *app) {
    /* Se o anel USB estiver cheio, mantém o índice para tentar na próxima volta. */
    if (app == NULL || !app->job.has_result ||
        app->job.next_emit_chunk >= app->job.chunk_count || app->hal.tx_line == NULL) {
        return;
    }
    uint32_t idx = app->job.next_emit_chunk;
    int n = protocol_format_job_result(app->tx_scratch, sizeof(app->tx_scratch),
                                       app->job.job_id, app->job.origin, app->job.unit,
                                       idx, app->job.chunk_count, app->job.chunks[idx]);
    if (n > 0 && app->hal.tx_line(app->hal.ctx, app->tx_scratch, (size_t)n)) {
        app->job.next_emit_chunk++;
    }
}

static bool append_json(char *buf, size_t *used, const char *fmt, ...) {
    /* Nunca entrega um bloco truncado, pois isso produziria JSON inválido. */
    if (*used >= APP_CHUNK_JSON_CAP) return false;
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(buf + *used, APP_CHUNK_JSON_CAP - *used, fmt, args);
    va_end(args);
    if (n < 0 || (size_t)n >= APP_CHUNK_JSON_CAP - *used) return false;
    *used += (size_t)n;
    return true;
}

static bool add_locus_chunks(ControllerApp *app) {
    /* Agrupa candidatos e pontos dos ramos em quadros menores que 1024 bytes. */
    const RlDesignResult *result = &app->active_lr;
    for (size_t base = 0U; base < result->candidate_count; base += 4U) {
        if (app->job.chunk_count >= APP_MAX_RESULT_CHUNKS) return false;
        char *buf = app->job.chunks[app->job.chunk_count];
        size_t used = 0U;
        if (!append_json(buf, &used, "{\"kind\":\"candidates\",\"start\":%lu,\"items\":[", (unsigned long)base)) return false;
        size_t end = base + 4U < result->candidate_count ? base + 4U : result->candidate_count;
        for (size_t i = base; i < end; i++) {
            const RlCandidate *c = &result->candidates[i];
            if (!append_json(buf, &used, "%s[%lu,%.6g,%.6g,%.6g,%.6g,%.6g,%s]",
                             i == base ? "" : ",", (unsigned long)i, c->kc, c->kp, c->ki, c->kd,
                             c->tf, c->valid ? "true" : "false")) return false;
        }
        if (!append_json(buf, &used, "]}")) return false;
        app->job.chunk_count++;
    }
    for (size_t base = 0U; base < result->branch_count; base += 4U) {
        if (app->job.chunk_count >= APP_MAX_RESULT_CHUNKS) return false;
        char *buf = app->job.chunks[app->job.chunk_count];
        size_t used = 0U;
        if (!append_json(buf, &used, "{\"kind\":\"branches\",\"start\":%lu,\"points\":[", (unsigned long)base)) return false;
        size_t end = base + 4U < result->branch_count ? base + 4U : result->branch_count;
        for (size_t i = base; i < end; i++) {
            const RlBranchPoint *p = &result->branches[i];
            if (!append_json(buf, &used, "%s[%.6g,[", i == base ? "" : ",", p->kc)) return false;
            for (uint8_t pole = 0U; pole < p->pole_count; pole++) {
                if (!append_json(buf, &used, "%s[%.6g,%.6g]", pole == 0U ? "" : ",",
                                 p->poles[pole].re, p->poles[pole].im)) return false;
            }
            if (!append_json(buf, &used, "]]")) return false;
        }
        if (!append_json(buf, &used, "]}")) return false;
        app->job.chunk_count++;
    }
    return true;
}

static bool format_locus_metadata(ControllerApp *app) {
    const RlDesignResult *result = &app->active_lr;
    char *buf = app->job.chunks[1];
    size_t used = 0U;
    if (!append_json(buf, &used,
                     "{\"kind\":\"locus_meta\",\"candidates_total\":%lu,"
                     "\"branches_points\":%lu,\"pade_order\":%u,\"open_poles\":[",
                     (unsigned long)result->candidate_count, (unsigned long)result->branch_count,
                     (unsigned int)result->pade_order)) return false;
    for (uint8_t i = 0U; i < result->open_loop_pole_count; i++) {
        if (!append_json(buf, &used, "%s[%.6g,%.6g]", i == 0U ? "" : ",",
                         result->open_loop_poles[i].re, result->open_loop_poles[i].im)) return false;
    }
    if (!append_json(buf, &used, "],\"open_zeros\":[")) return false;
    for (uint8_t i = 0U; i < result->open_loop_zero_count; i++) {
        if (!append_json(buf, &used, "%s[%.6g,%.6g]", i == 0U ? "" : ",",
                         result->open_loop_zeros[i].re, result->open_loop_zeros[i].im)) return false;
    }
    if (!append_json(buf, &used, "],\"dg_dc\":[")) return false;
    for (uint8_t i = 0U; i <= result->dg_dc.degree; i++) {
        if (!append_json(buf, &used, "%s%.6g", i == 0U ? "" : ",",
                         result->dg_dc.coeffs[i])) return false;
    }
    if (!append_json(buf, &used, "],\"ng_nc\":[")) return false;
    for (uint8_t i = 0U; i <= result->ng_nc.degree; i++) {
        if (!append_json(buf, &used, "%s%.6g", i == 0U ? "" : ",",
                         result->ng_nc.coeffs[i])) return false;
    }
    return append_json(buf, &used, "]}");
}

static bool add_locus_sensitivity(ControllerApp *app) {
    if (app->job.chunk_count >= APP_MAX_RESULT_CHUNKS) return false;
    const RlDesignResult *result = &app->active_lr;
    char *buf = app->job.chunks[app->job.chunk_count];
    size_t used = 0U;
    if (!append_json(buf, &used, "{\"kind\":\"sensitivity\",\"cases\":[")) return false;
    for (unsigned int case_index = 0U; case_index < 3U; case_index++) {
        double factor = case_index == 0U ? 0.9 : case_index == 1U ? 1.0 : 1.1;
        double gain = app->selected_candidate.kc * factor;
        RlPoly characteristic = {0};
        RlComplex poles[RL_MAX_DEGREE] = {0};
        uint8_t count = 0U;
        double residual = 0.0;
        if (!rl_poly_add_scaled(&result->dg_dc, &result->ng_nc, gain, &characteristic) ||
            !rl_find_roots(&characteristic, poles, &count, &residual)) return false;
        if (!append_json(buf, &used, "%s{\"kc\":%.6g,\"residual\":%.6g,\"poles\":[",
                         case_index == 0U ? "" : ",", gain, residual)) return false;
        for (uint8_t i = 0U; i < count; i++) {
            if (!append_json(buf, &used, "%s[%.6g,%.6g]", i == 0U ? "" : ",",
                             poles[i].re, poles[i].im)) return false;
        }
        if (!append_json(buf, &used, "]}")) return false;
    }
    if (!append_json(buf, &used, "]}")) return false;
    app->job.chunk_count++;
    return true;
}

static bool add_simulation_chunks(ControllerApp *app, const SimResult *result,
                                  const char *series) {
    /* Cada ponto contém tempo, referência, RPM prevista e duty aplicado. */
    for (size_t base = 0U; base < result->count; base += 8U) {
        if (app->job.chunk_count >= APP_MAX_RESULT_CHUNKS) return false;
        char *buf = app->job.chunks[app->job.chunk_count];
        size_t used = 0U;
        if (!append_json(buf, &used, "{\"kind\":\"series\",\"series\":\"%s\",\"start\":%lu,\"points\":[",
                         series, (unsigned long)base)) return false;
        size_t end = base + 8U < result->count ? base + 8U : result->count;
        for (size_t i = base; i < end; i++) {
            if (!append_json(buf, &used, "%s[%.5g,%.6g,%.6g,%.5g]", i == base ? "" : ",",
                             result->t_s[i], result->r_rpm[i], result->y_rpm[i],
                             result->u_applied[i])) return false;
        }
        if (!append_json(buf, &used, "]}")) return false;
        app->job.chunk_count++;
    }
    return true;
}

bool app_math_step(ControllerApp *app) {
    if (app == NULL || !app->job.pending) {
        return false;
    }

    /* Cálculos pesados só podem ocorrer com o motor desabilitado */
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
        app->model_validated = false;
        app->fit_sample_count = (uint32_t)app->id_sample_count;
        app->fit_generation = app->identification_generation;
        app->has_selected_candidate = false;
        app->active_tustin = (TustinCoeffs){0};
        app->has_applied_design = false;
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
        app_replay_result(app);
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
                       "{\"design_id\":\"%s\",\"model_id\":\"%s\",\"candidate_index\":%lu,"
                       "\"kc\":%.6f,\"kp\":%.6f,\"ki\":%.6f,\"kd\":%.6f,\"tf\":%.6f,"
                       "\"sd\":[%.4f,%.4f]}",
                       app->active_design_id,
                       app->active_model_id,
                       (unsigned long)app->active_lr.best_index,
                       app->selected_candidate.kc,
                       app->selected_candidate.kp,
                       app->selected_candidate.ki,
                       app->selected_candidate.kd,
                       app->selected_candidate.tf,
                       app->active_lr.sd.re,
                       app->active_lr.sd.im);
        if (!format_locus_metadata(app) || !add_locus_sensitivity(app) ||
            !add_locus_chunks(app)) {
            app->job.pending = false;
            int n = protocol_format_job_error(app->tx_scratch, sizeof(app->tx_scratch),
                                              app->job.job_id, "RESULT_TOO_LARGE",
                                              "Resultado do LR excede o buffer estatico");
            app_emit_line(app, n);
            return false;
        }
        app->job.has_result = true;
        app->job.pending = false;
        app_replay_result(app);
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
            .kd = app->use_pi_baseline ? 0.0 : app->selected_candidate.kd,
            .tf = app->selected_candidate.tf,
            .kaw = 1.0,
            .ts = app->active_tustin.ts,
            .u_min = (double)app->safety.limits.min_duty,
            .u_max = (double)app->safety.limits.max_duty,
            .u_bias = 0.0,
        };
        if (!sim_run_closed_loop_discrete(&app->active_model, &sim_pid, &app->job.sim_cfg, &app->last_sim) ||
            !sim_run_closed_loop_continuous(&app->active_model, &sim_pid,
                                            &app->job.sim_cfg, &app->last_sim_continuous)) {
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
                       "{\"points\":%lu,\"overshoot_pct\":%.3f,\"settling_s\":%.4f,"
                       "\"settled\":%s,\"iae\":%.4f,\"ise\":%.4f}",
                       (unsigned long)app->last_sim.count,
                       app->last_sim.metrics.overshoot_pct,
                       app->last_sim.metrics.settling_time_2pct_s,
                       app->last_sim.metrics.settled ? "true" : "false",
                       app->last_sim.metrics.iae,
                       app->last_sim.metrics.ise);
        if (!add_simulation_chunks(app, &app->last_sim_continuous, "continuous") ||
            !add_simulation_chunks(app, &app->last_sim, "discrete")) {
            app->job.pending = false;
            int n = protocol_format_job_error(app->tx_scratch, sizeof(app->tx_scratch),
                                              app->job.job_id, "RESULT_TOO_LARGE",
                                              "Series excedem o buffer estatico");
            app_emit_line(app, n);
            return false;
        }
        app->job.has_result = true;
        app->job.pending = false;
        app_replay_result(app);
        return true;
    }

    app->job.pending = false;
    return false;
}

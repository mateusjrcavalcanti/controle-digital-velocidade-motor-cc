/*
 * Identificação de planta de primeira ordem com atraso.
 * O ajuste usa o duty aplicado em cada amostra, inclusive a rampa de segurança, e permite validar o modelo em outra coleta.
 */
#include "identification.h"

#include <float.h>
#include <math.h>

double id_predict_fopdt(const FopdtModel *model, double t_rel_s) {
    if (model == NULL || !model->valid || !isfinite(t_rel_s)) {
        return 0.0;
    }
    if (t_rel_s < model->theta_s) {
        return model->y0;
    }
    double delta_u = model->u1 - model->u0;
    double exponent = -(t_rel_s - model->theta_s) / model->tau_s;
    return model->y0 + (model->k_gain * delta_u * (1.0 - exp(exponent)));
}

static double eval_sse(const IdSample *samples,
                       size_t count,
                       double step_time_s,
                       double y0,
                       double u0,
                       double k_gain,
                       double tau_s,
                       double theta_s) {
    double sse = 0.0;
    double y_hat = y0;
    /* Integra a planta com a entrada real em retenção de ordem zero.
       Assim, a rampa de duty não é confundida com atraso da planta. */
    size_t input_index = 0U;
    for (size_t i = 0; i < count; i++) {
        if (i > 0U) {
            double dt = samples[i].t_s - samples[i - 1U].t_s;
            double delayed_t = samples[i - 1U].t_s - theta_s;
            while (input_index + 1U < count && samples[input_index + 1U].t_s <= delayed_t) {
                input_index++;
            }
            double delayed_u = delayed_t < step_time_s ? u0 : samples[input_index].u;
            double y_eq = y0 + k_gain * (delayed_u - u0);
            y_hat += (1.0 - exp(-dt / tau_s)) * (y_eq - y_hat);
        }
        if (samples[i].t_s < step_time_s) continue;
        double err = samples[i].y - y_hat;
        sse += err * err;
    }
    return sse;
}

bool id_compute_input_prediction_metrics(const IdSample *samples,
                                         size_t count,
                                         const FopdtModel *model,
                                         double step_time_s,
                                         IdMetrics *out) {
    if (samples == NULL || count < 2U || model == NULL || !model->valid || out == NULL ||
        !isfinite(step_time_s) || model->tau_s <= 0.0) return false;
    *out = (IdMetrics){0};
    double y_hat = model->y0;
    /* Usa os parâmetros ajustados em outra coleta e o duty medido nessa coleta. */
    double sum_sq = 0.0, sum_abs = 0.0, sum_bias = 0.0;
    size_t input_index = 0U, n = 0U;
    for (size_t i = 0U; i < count; i++) {
        if (!isfinite(samples[i].t_s) || !isfinite(samples[i].u) || !isfinite(samples[i].y) ||
            (i > 0U && samples[i].t_s < samples[i - 1U].t_s)) return false;
        if (i > 0U) {
            double dt = samples[i].t_s - samples[i - 1U].t_s;
            double delayed_t = samples[i - 1U].t_s - model->theta_s;
            while (input_index + 1U < count && samples[input_index + 1U].t_s <= delayed_t) {
                input_index++;
            }
            double delayed_u = delayed_t < step_time_s ? model->u0 : samples[input_index].u;
            double y_eq = model->y0 + model->k_gain * (delayed_u - model->u0);
            y_hat += (1.0 - exp(-dt / model->tau_s)) * (y_eq - y_hat);
        }
        if (samples[i].t_s < step_time_s) continue;
        double err = samples[i].y - y_hat;
        sum_sq += err * err;
        sum_abs += fabs(err);
        sum_bias += err;
        n++;
    }
    if (n == 0U) return false;
    out->rmse = sqrt(sum_sq / (double)n);
    out->mae = sum_abs / (double)n;
    out->bias = sum_bias / (double)n;
    out->valid = isfinite(out->rmse) && isfinite(out->mae) && isfinite(out->bias);
    return out->valid;
}

bool id_compute_prediction_metrics(const IdSample *samples,
                                   size_t count,
                                   const FopdtModel *model,
                                   double step_time_s,
                                   IdMetrics *out) {
    if (samples == NULL || model == NULL || out == NULL || !model->valid ||
        count == 0 || !isfinite(step_time_s)) {
        return false;
    }

    *out = (IdMetrics){0};
    double sum_sq = 0.0;
    double sum_abs = 0.0;
    double sum_bias = 0.0;
    double iae = 0.0;
    double ise = 0.0;
    size_t n_post = 0;
    double prev_t = 0.0;
    double prev_abs = 0.0;
    double prev_sq = 0.0;
    bool has_prev = false;

    for (size_t i = 0; i < count; i++) {
        if (!isfinite(samples[i].t_s) || !isfinite(samples[i].y)) {
            return false;
        }
        double t_rel = samples[i].t_s - step_time_s;
        if (t_rel < 0.0) {
            continue;
        }
        double y_hat = id_predict_fopdt(model, t_rel);
        double err = samples[i].y - y_hat;
        double abs_e = fabs(err);
        double sq_e = err * err;

        sum_sq += sq_e;
        sum_abs += abs_e;
        sum_bias += err;
        n_post++;

        if (has_prev && samples[i].t_s > prev_t) {
            double dt = samples[i].t_s - prev_t;
            iae += 0.5 * (abs_e + prev_abs) * dt;
            ise += 0.5 * (sq_e + prev_sq) * dt;
        }
        prev_t = samples[i].t_s;
        prev_abs = abs_e;
        prev_sq = sq_e;
        has_prev = true;
    }

    if (n_post == 0) {
        return false;
    }

    out->rmse = sqrt(sum_sq / (double)n_post);
    out->mae = sum_abs / (double)n_post;
    out->bias = sum_bias / (double)n_post;
    out->iae = iae;
    out->ise = ise;
    out->valid = isfinite(out->rmse) && isfinite(out->mae) && isfinite(out->bias);
    return out->valid;
}

bool id_compute_step_metrics(const double *t_s,
                             const double *y,
                             size_t count,
                             double step_time_s,
                             double y0,
                             double target_y,
                             IdMetrics *out) {
    if (t_s == NULL || y == NULL || out == NULL || count < 2 ||
        !isfinite(step_time_s) || !isfinite(y0) || !isfinite(target_y)) {
        return false;
    }

    *out = (IdMetrics){0};
    double delta_target = target_y - y0;
    double abs_step = fabs(delta_target);
    double dir = (delta_target >= 0.0) ? 1.0 : -1.0;

    double sum_sq = 0.0;
    double sum_abs = 0.0;
    double sum_bias = 0.0;
    double iae = 0.0;
    double ise = 0.0;
    size_t n_post = 0;

    double t10 = -1.0;
    double t90 = -1.0;
    double max_overshoot = 0.0;
    double max_drop = 0.0;

    double prev_t = 0.0;
    double prev_abs = 0.0;
    double prev_sq = 0.0;
    bool has_prev = false;

    for (size_t i = 0; i < count; i++) {
        if (!isfinite(t_s[i]) || !isfinite(y[i])) {
            return false;
        }
        if (t_s[i] < step_time_s) {
            continue;
        }
        double err = target_y - y[i];
        double abs_e = fabs(err);
        double sq_e = err * err;

        sum_sq += sq_e;
        sum_abs += abs_e;
        sum_bias += err;
        n_post++;

        if (has_prev && t_s[i] > prev_t) {
            double dt = t_s[i] - prev_t;
            iae += 0.5 * (abs_e + prev_abs) * dt;
            ise += 0.5 * (sq_e + prev_sq) * dt;
        }
        prev_t = t_s[i];
        prev_abs = abs_e;
        prev_sq = sq_e;
        has_prev = true;

        if (abs_step > 1e-9) {
            double progress = (y[i] - y0) * dir / abs_step;
            if (t10 < 0.0 && progress >= 0.10) {
                t10 = t_s[i];
            }
            if (t90 < 0.0 && progress >= 0.90) {
                t90 = t_s[i];
            }
            double ov = (y[i] - target_y) * dir / abs_step * 100.0;
            if (ov > max_overshoot) {
                max_overshoot = ov;
            }
        } else {
            double drop = fabs(target_y - y[i]);
            if (drop > max_drop) {
                max_drop = drop;
            }
        }
    }

    if (n_post == 0) {
        return false;
    }

    double band = (abs_step > 1e-9) ? (0.02 * abs_step) : (0.02 * fmax(fabs(target_y), 1.0));
    size_t last_out_idx = 0;
    bool any_out = false;
    for (size_t i = 0; i < count; i++) {
        if (t_s[i] < step_time_s) {
            continue;
        }
        if (fabs(y[i] - target_y) > band) {
            last_out_idx = i;
            any_out = true;
        }
    }

    if (!any_out) {
        out->settled = true;
        out->settling_time_2pct_s = 0.0;
    } else if (last_out_idx + 1U < count) {
        out->settled = true;
        out->settling_time_2pct_s = t_s[last_out_idx + 1U] - step_time_s;
    } else {
        out->settled = false;
        out->settling_time_2pct_s = -1.0;
    }

    out->rmse = sqrt(sum_sq / (double)n_post);
    out->mae = sum_abs / (double)n_post;
    out->bias = sum_bias / (double)n_post;
    out->iae = iae;
    out->ise = ise;
    out->rise_time_10_90_s = (t10 >= 0.0 && t90 >= t10) ? (t90 - t10) : -1.0;
    out->overshoot_pct = max_overshoot;
    out->max_drop = max_drop;
    out->recovery_time_s = out->settled ? out->settling_time_2pct_s : -1.0;
    out->valid = true;
    return true;
}

bool id_fit_fopdt(const IdSample *samples,
                  size_t count,
                  const IdFitOptions *opts,
                  FopdtModel *out_model,
                  IdMetrics *out_metrics,
                  uint32_t *out_iterations) {
    if (samples == NULL || opts == NULL || out_model == NULL ||
        count < 8 || count > ID_MAX_SAMPLES) {
        return false;
    }

    *out_model = (FopdtModel){0};
    if (out_metrics != NULL) {
        *out_metrics = (IdMetrics){0};
    }
    if (out_iterations != NULL) {
        *out_iterations = 0;
    }

    if (!isfinite(opts->step_time_s) || !isfinite(opts->tau_min_s) ||
        !isfinite(opts->tau_max_s) || !isfinite(opts->theta_max_s) ||
        opts->tau_min_s <= 0.0 || opts->tau_max_s <= opts->tau_min_s ||
        opts->theta_max_s < 0.0) {
        return false;
    }

    for (size_t i = 0; i < count; i++) {
        if (!isfinite(samples[i].t_s) || !isfinite(samples[i].u) || !isfinite(samples[i].y)) {
            return false;
        }
        if (i > 0 && samples[i].t_s < samples[i - 1].t_s) {
            return false;
        }
    }

    double t_end = samples[count - 1].t_s;
    if (t_end <= opts->step_time_s) {
        return false;
    }

    double pre_start = (opts->pre_window_s > 0.0)
                           ? (opts->step_time_s - opts->pre_window_s)
                           : samples[0].t_s;
    double sum_u0 = 0.0;
    double sum_y0 = 0.0;
    size_t n0 = 0;
    for (size_t i = 0; i < count; i++) {
        if (samples[i].t_s >= pre_start && samples[i].t_s < opts->step_time_s) {
            sum_u0 += samples[i].u;
            sum_y0 += samples[i].y;
            n0++;
        }
    }
    if (n0 == 0) {
        for (size_t i = 0; i < count; i++) {
            if (samples[i].t_s <= opts->step_time_s) {
                sum_u0 += samples[i].u;
                sum_y0 += samples[i].y;
                n0++;
            }
        }
    }
    if (n0 == 0) {
        return false;
    }

    double u0 = sum_u0 / (double)n0;
    double y0 = sum_y0 / (double)n0;

    double steady_start = (opts->steady_window_s > 0.0)
                              ? (t_end - opts->steady_window_s)
                              : (opts->step_time_s + 0.8 * (t_end - opts->step_time_s));
    if (steady_start <= opts->step_time_s) {
        steady_start = opts->step_time_s + 0.5 * (t_end - opts->step_time_s);
    }

    double sum_u1 = 0.0;
    double sum_yf = 0.0;
    size_t n1 = 0;
    for (size_t i = 0; i < count; i++) {
        if (samples[i].t_s >= steady_start) {
            sum_u1 += samples[i].u;
            sum_yf += samples[i].y;
            n1++;
        }
    }
    if (n1 == 0) {
        return false;
    }

    double u1 = sum_u1 / (double)n1;
    double yf = sum_yf / (double)n1;
    double delta_u = u1 - u0;
    double delta_y = yf - y0;

    if (fabs(delta_u) < 1e-9) {
        return false;
    }

    double k_gain = delta_y / delta_u;

    /* Estimativa inicial de tau pela passagem em 63,2% da resposta */
    double y63 = y0 + (0.6321205588285577 * delta_y);
    double tau_guess = 0.25 * (t_end - opts->step_time_s);
    double dir = (delta_y >= 0.0) ? 1.0 : -1.0;
    for (size_t i = 1; i < count; i++) {
        if (samples[i].t_s < opts->step_time_s) {
            continue;
        }
        if ((samples[i].y - y63) * dir >= 0.0 && (samples[i - 1].y - y63) * dir <= 0.0) {
            double dy = samples[i].y - samples[i - 1].y;
            double frac = (fabs(dy) > 1e-12) ? ((y63 - samples[i - 1].y) / dy) : 0.0;
            if (frac < 0.0) {
                frac = 0.0;
            }
            if (frac > 1.0) {
                frac = 1.0;
            }
            double t_cross = samples[i - 1].t_s + frac * (samples[i].t_s - samples[i - 1].t_s);
            tau_guess = t_cross - opts->step_time_s;
            break;
        }
    }
    if (tau_guess < opts->tau_min_s) {
        tau_guess = opts->tau_min_s;
    }
    if (tau_guess > opts->tau_max_s) {
        tau_guess = opts->tau_max_s;
    }

    double best_tau = tau_guess;
    double best_theta = 0.0;
    double best_sse = DBL_MAX;

    /* Busca inicial limitada em tau e theta */
    const size_t n_theta = (opts->theta_max_s > 0.0) ? 21U : 1U;
    const size_t n_tau = 25U;
    double log_tau_min = log(opts->tau_min_s);
    double log_tau_max = log(opts->tau_max_s);

    for (size_t it = 0; it < n_theta; it++) {
        double theta = (n_theta > 1U)
                           ? (opts->theta_max_s * (double)it / (double)(n_theta - 1U))
                           : 0.0;
        for (size_t iu = 0; iu < n_tau; iu++) {
            double tau = exp(log_tau_min + (log_tau_max - log_tau_min) * (double)iu / (double)(n_tau - 1U));
            double sse = eval_sse(samples, count, opts->step_time_s, y0, u0, k_gain, tau, theta);
            if (sse < best_sse) {
                best_sse = sse;
                best_tau = tau;
                best_theta = theta;
            }
        }
    }

    /* Também avalia a estimativa obtida pelo ponto de 63,2% */
    double sse_guess = eval_sse(samples, count, opts->step_time_s, y0, u0, k_gain, tau_guess, best_theta);
    if (sse_guess < best_sse) {
        best_sse = sse_guess;
        best_tau = tau_guess;
    }

    /* Refina tau e theta com passos decrescentes e limites físicos */
    double step_tau = 0.25 * (opts->tau_max_s - opts->tau_min_s);
    if (step_tau > 0.5 * best_tau) {
        step_tau = 0.5 * best_tau;
    }
    double step_theta = (opts->theta_max_s > 0.0) ? (0.15 * opts->theta_max_s) : 0.0;

    uint32_t max_iters = (opts->max_iterations > 0U) ? opts->max_iterations : 80U;
    uint32_t iters = 0U;

    while (iters < max_iters && (step_tau > 1e-6 || step_theta > 1e-6)) {
        bool improved = false;
        const double tau_candidates[2] = {best_tau - step_tau, best_tau + step_tau};
        for (size_t k = 0; k < 2; k++) {
            double cand_tau = tau_candidates[k];
            if (cand_tau < opts->tau_min_s) {
                cand_tau = opts->tau_min_s;
            }
            if (cand_tau > opts->tau_max_s) {
                cand_tau = opts->tau_max_s;
            }
            double sse = eval_sse(samples, count, opts->step_time_s, y0, u0, k_gain, cand_tau, best_theta);
            if (sse + 1e-12 < best_sse) {
                best_sse = sse;
                best_tau = cand_tau;
                improved = true;
            }
        }

        if (opts->theta_max_s > 0.0 && step_theta > 1e-7) {
            const double theta_candidates[2] = {best_theta - step_theta, best_theta + step_theta};
            for (size_t k = 0; k < 2; k++) {
                double cand_theta = theta_candidates[k];
                if (cand_theta < 0.0) {
                    cand_theta = 0.0;
                }
                if (cand_theta > opts->theta_max_s) {
                    cand_theta = opts->theta_max_s;
                }
                double sse = eval_sse(samples, count, opts->step_time_s, y0, u0, k_gain, best_tau, cand_theta);
                if (sse + 1e-12 < best_sse) {
                    best_sse = sse;
                    best_theta = cand_theta;
                    improved = true;
                }
            }
        }

        iters++;
        if (!improved) {
            step_tau *= 0.5;
            step_theta *= 0.5;
        }
    }

    out_model->k_gain = k_gain;
    out_model->tau_s = best_tau;
    out_model->theta_s = best_theta;
    out_model->u0 = u0;
    out_model->u1 = u1;
    out_model->y0 = y0;
    out_model->yf = yf;
    out_model->valid = isfinite(k_gain) && isfinite(best_tau) && isfinite(best_theta) &&
                       best_tau > 0.0 && best_theta >= 0.0;

    if (out_iterations != NULL) {
        *out_iterations = iters;
    }

    if (out_metrics != NULL && out_model->valid) {
        if (!id_compute_input_prediction_metrics(samples, count, out_model, opts->step_time_s, out_metrics)) {
            out_model->valid = false;
            return false;
        }
    }

    return out_model->valid;
}

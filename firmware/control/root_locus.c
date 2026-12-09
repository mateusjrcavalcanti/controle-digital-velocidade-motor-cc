/*
 * Cálculos do lugar das raízes em C11 puro: polinômios, raízes, varredura de ganhos e seleção de candidatos que atendem às metas de projeto.
 */
#include "root_locus.h"

#include <float.h>
#include <math.h>

#define RL_PI 3.14159265358979323846

static RlComplex c_sub(RlComplex a, RlComplex b) {
    return (RlComplex){a.re - b.re, a.im - b.im};
}

static RlComplex c_mul(RlComplex a, RlComplex b) {
    return (RlComplex){(a.re * b.re) - (a.im * b.im), (a.re * b.im) + (a.im * b.re)};
}

static RlComplex c_div(RlComplex a, RlComplex b, bool *ok) {
    double denom = (b.re * b.re) + (b.im * b.im);
    if (denom <= 1e-24 || !isfinite(denom)) {
        if (ok != NULL) {
            *ok = false;
        }
        return (RlComplex){0.0, 0.0};
    }
    if (ok != NULL) {
        *ok = true;
    }
    return (RlComplex){((a.re * b.re) + (a.im * b.im)) / denom,
                       ((a.im * b.re) - (a.re * b.im)) / denom};
}

static double c_abs(RlComplex a) {
    return hypot(a.re, a.im);
}

static double wrap_angle_0_2pi(double angle) {
    double two_pi = 2.0 * RL_PI;
    double res = fmod(angle, two_pi);
    if (res < 0.0) {
        res += two_pi;
    }
    return res;
}

static double wrap_angle_pi(double angle) {
    double two_pi = 2.0 * RL_PI;
    double res = fmod(angle + RL_PI, two_pi);
    if (res < 0.0) {
        res += two_pi;
    }
    return res - RL_PI;
}

static uint8_t effective_degree(const RlPoly *poly) {
    uint8_t deg = poly->degree;
    if (deg > RL_MAX_DEGREE) {
        deg = RL_MAX_DEGREE;
    }
    while (deg > 0 && fabs(poly->coeffs[deg]) <= 1e-14) {
        deg--;
    }
    return deg;
}

RlComplex rl_poly_eval(const RlPoly *poly, RlComplex s) {
    if (poly == NULL) {
        return (RlComplex){0.0, 0.0};
    }
    uint8_t deg = poly->degree;
    if (deg > RL_MAX_DEGREE) {
        deg = RL_MAX_DEGREE;
    }
    RlComplex acc = {poly->coeffs[deg], 0.0};
    for (int i = (int)deg - 1; i >= 0; i--) {
        acc = c_mul(acc, s);
        acc.re += poly->coeffs[i];
    }
    return acc;
}

bool rl_poly_mul(const RlPoly *a, const RlPoly *b, RlPoly *out) {
    if (a == NULL || b == NULL || out == NULL) {
        return false;
    }
    uint8_t da = effective_degree(a);
    uint8_t db = effective_degree(b);
    if ((uint16_t)da + (uint16_t)db > RL_MAX_DEGREE) {
        return false;
    }

    RlPoly prod = {0};
    prod.degree = (uint8_t)(da + db);
    for (uint8_t i = 0; i <= da; i++) {
        for (uint8_t j = 0; j <= db; j++) {
            prod.coeffs[i + j] += a->coeffs[i] * b->coeffs[j];
        }
    }
    *out = prod;
    return true;
}

bool rl_poly_add_scaled(const RlPoly *a, const RlPoly *b, double scale_b, RlPoly *out) {
    if (a == NULL || b == NULL || out == NULL || !isfinite(scale_b)) {
        return false;
    }
    uint8_t max_deg = (a->degree > b->degree) ? a->degree : b->degree;
    if (max_deg > RL_MAX_DEGREE) {
        return false;
    }
    RlPoly res = {0};
    for (uint8_t i = 0; i <= max_deg; i++) {
        double ca = (i <= a->degree) ? a->coeffs[i] : 0.0;
        double cb = (i <= b->degree) ? (scale_b * b->coeffs[i]) : 0.0;
        res.coeffs[i] = ca + cb;
    }
    res.degree = max_deg;
    res.degree = effective_degree(&res);
    *out = res;
    return true;
}

bool rl_find_roots(const RlPoly *poly,
                   RlComplex *out_roots,
                   uint8_t *out_count,
                   double *out_max_residual) {
    if (poly == NULL || out_roots == NULL || out_count == NULL) {
        return false;
    }

    uint8_t deg = effective_degree(poly);
    *out_count = 0;
    if (out_max_residual != NULL) {
        *out_max_residual = 0.0;
    }
    if (deg == 0) {
        return false;
    }

    double lead = poly->coeffs[deg];
    if (!isfinite(lead) || fabs(lead) <= 1e-18) {
        return false;
    }

    /* Separa primeiro as raízes exatas em s = 0 */
    uint8_t zero_roots = 0;
    while (zero_roots < deg && fabs(poly->coeffs[zero_roots]) <= 1e-18) {
        out_roots[zero_roots] = (RlComplex){0.0, 0.0};
        zero_roots++;
    }

    uint8_t rem_deg = (uint8_t)(deg - zero_roots);
    if (rem_deg == 0) {
        *out_count = deg;
        return true;
    }

    RlPoly monic = {0};
    monic.degree = rem_deg;
    for (uint8_t i = 0; i <= rem_deg; i++) {
        monic.coeffs[i] = poly->coeffs[i + zero_roots] / lead;
        if (!isfinite(monic.coeffs[i])) {
            return false;
        }
    }

    if (rem_deg == 1) {
        out_roots[zero_roots] = (RlComplex){-monic.coeffs[0], 0.0};
        *out_count = deg;
        if (out_max_residual != NULL) {
            *out_max_residual = c_abs(rl_poly_eval(&monic, out_roots[zero_roots]));
        }
        return true;
    }

    /* Limite de Fujiwara para iniciar Durand-Kerner em escala adequada */
    double radius = 1.0;
    for (uint8_t k = 1; k <= rem_deg; k++) {
        double mag = fabs(monic.coeffs[rem_deg - k]);
        if (mag > 0.0) {
            double term = 2.0 * pow(mag, 1.0 / (double)k);
            if (term > radius) {
                radius = term;
            }
        }
    }
    if (!isfinite(radius) || radius < 1.0) {
        radius = 1.0;
    }

    RlComplex roots[RL_MAX_DEGREE];
    for (uint8_t i = 0; i < rem_deg; i++) {
        double angle = ((2.0 * RL_PI * (double)i) / (double)rem_deg) + 0.137;
        roots[i] = (RlComplex){radius * cos(angle), radius * sin(angle)};
    }

    const uint32_t max_iters = 500U;
    for (uint32_t iter = 0; iter < max_iters; iter++) {
        double max_step = 0.0;
        for (uint8_t i = 0; i < rem_deg; i++) {
            RlComplex denom = {1.0, 0.0};
            for (uint8_t j = 0; j < rem_deg; j++) {
                if (i != j) {
                    denom = c_mul(denom, c_sub(roots[i], roots[j]));
                }
            }
            bool div_ok = true;
            RlComplex val = rl_poly_eval(&monic, roots[i]);
            RlComplex delta = c_div(val, denom, &div_ok);
            if (!div_ok) {
                /* Perturbação pequena para escapar de raízes coincidentes */
                roots[i].re += 1e-5 * ((double)i + 1.0);
                roots[i].im -= 1e-5 * ((double)i + 1.0);
                continue;
            }
            roots[i] = c_sub(roots[i], delta);
            double step_mag = c_abs(delta);
            if (step_mag > max_step) {
                max_step = step_mag;
            }
        }
        if (max_step < 1e-11) {
            break;
        }
    }

    double max_res = 0.0;
    for (uint8_t i = 0; i < rem_deg; i++) {
        if (fabs(roots[i].im) < 1e-9) {
            roots[i].im = 0.0;
        }
        if (!isfinite(roots[i].re) || !isfinite(roots[i].im)) {
            return false;
        }
        double res = c_abs(rl_poly_eval(&monic, roots[i]));
        if (res > max_res) {
            max_res = res;
        }
        out_roots[zero_roots + i] = roots[i];
    }

    *out_count = deg;
    if (out_max_residual != NULL) {
        *out_max_residual = max_res;
    }
    return isfinite(max_res);
}

bool rl_targets_from_specs(double overshoot_pct,
                           double settling_s,
                           double *out_zeta,
                           double *out_omega_n,
                           RlComplex *out_sd) {
    if (out_zeta == NULL || out_omega_n == NULL || out_sd == NULL) {
        return false;
    }
    if (!isfinite(overshoot_pct) || !isfinite(settling_s) ||
        overshoot_pct <= 0.0 || overshoot_pct >= 100.0 || settling_s <= 0.0) {
        return false;
    }

    double mp = overshoot_pct / 100.0;
    double ln_mp = log(mp);
    double zeta = -ln_mp / sqrt((RL_PI * RL_PI) + (ln_mp * ln_mp));
    double omega_n = 4.0 / (zeta * settling_s);
    double omega_d = omega_n * sqrt(fmax(0.0, 1.0 - (zeta * zeta)));

    *out_zeta = zeta;
    *out_omega_n = omega_n;
    *out_sd = (RlComplex){-zeta * omega_n, omega_d};
    return isfinite(zeta) && isfinite(omega_n) && isfinite(out_sd->re) && isfinite(out_sd->im);
}

bool rl_build_open_loop(const FopdtModel *plant,
                        double z1,
                        double z2,
                        double tf,
                        uint8_t pade_order,
                        RlPoly *out_ng_nc,
                        RlPoly *out_dg_dc) {
    if (plant == NULL || !plant->valid || out_ng_nc == NULL || out_dg_dc == NULL ||
        !isfinite(z1) || !isfinite(z2) || !isfinite(tf) || tf <= 0.0) {
        return false;
    }

    /* Planta: numerador Ng = K e denominador Dg = tau*s + 1 */
    RlPoly ng = {.coeffs = {plant->k_gain}, .degree = 0};
    RlPoly dg = {.coeffs = {1.0, plant->tau_s}, .degree = 1};

    if (pade_order >= 1U && plant->theta_s > 1e-6) {
        double half_theta = 0.5 * plant->theta_s;
        RlPoly pade_n = {.coeffs = {1.0, -half_theta}, .degree = 1};
        RlPoly pade_d = {.coeffs = {1.0, half_theta}, .degree = 1};
        if (!rl_poly_mul(&ng, &pade_n, &ng) || !rl_poly_mul(&dg, &pade_d, &dg)) {
            return false;
        }
    }

    /* Controlador: Nc = (s + z1)*(s + z2), Dc = s*(1 + Tf*s) */
    RlPoly nc = {.coeffs = {z1 * z2, z1 + z2, 1.0}, .degree = 2};
    RlPoly dc = {.coeffs = {0.0, 1.0, tf}, .degree = 2};

    return rl_poly_mul(&ng, &nc, out_ng_nc) && rl_poly_mul(&dg, &dc, out_dg_dc);
}

static void match_roots_to_prev(const RlComplex *prev, RlComplex *curr, uint8_t count) {
    bool used[RL_MAX_DEGREE] = {false};
    RlComplex ordered[RL_MAX_DEGREE];

    for (uint8_t i = 0; i < count; i++) {
        uint8_t best_j = i;
        double best_dist = DBL_MAX;
        for (uint8_t j = 0; j < count; j++) {
            if (used[j]) {
                continue;
            }
            double dist = c_abs(c_sub(prev[i], curr[j]));
            if (dist < best_dist) {
                best_dist = dist;
                best_j = j;
            }
        }
        used[best_j] = true;
        ordered[i] = curr[best_j];
    }

    for (uint8_t i = 0; i < count; i++) {
        curr[i] = ordered[i];
    }
}

bool rl_sweep_locus(const RlPoly *ng_nc,
                    const RlPoly *dg_dc,
                    double kc_max,
                    size_t num_points,
                    RlBranchPoint *out_branches,
                    size_t *out_count) {
    if (ng_nc == NULL || dg_dc == NULL || out_branches == NULL || out_count == NULL ||
        num_points == 0 || num_points > RL_MAX_GAINS || !isfinite(kc_max) || kc_max <= 0.0) {
        return false;
    }

    *out_count = 0;
    for (size_t i = 0; i < num_points; i++) {
        double kc = (num_points == 1U) ? 0.0 : (kc_max * (double)i / (double)(num_points - 1U));
        RlPoly char_poly = {0};
        if (!rl_poly_add_scaled(dg_dc, ng_nc, kc, &char_poly)) {
            return false;
        }
        RlBranchPoint *pt = &out_branches[i];
        *pt = (RlBranchPoint){0};
        pt->kc = kc;
        if (!rl_find_roots(&char_poly, pt->poles, &pt->pole_count, &pt->max_residual)) {
            return false;
        }
        if (i > 0 && pt->pole_count == out_branches[i - 1].pole_count) {
            match_roots_to_prev(out_branches[i - 1].poles, pt->poles, pt->pole_count);
        }
        *out_count = i + 1U;
    }

    return true;
}

static bool evaluate_candidate_at(const FopdtModel *plant,
                                  RlComplex sd,
                                  double z1,
                                  double tf,
                                  uint8_t pade_order,
                                  RlCandidate *out_cand) {
    *out_cand = (RlCandidate){0};
    out_cand->z1 = z1;
    out_cand->tf = tf;
    out_cand->sd = sd;

    /* Avalia H(sd) = G(sd) * (sd + z1) / (sd * (1 + Tf * sd)) */
    RlComplex ng = {plant->k_gain, 0.0};
    RlComplex dg = {1.0 + (plant->tau_s * sd.re), plant->tau_s * sd.im};
    if (pade_order >= 1U && plant->theta_s > 1e-6) {
        double ht = 0.5 * plant->theta_s;
        RlComplex pn = {1.0 - (ht * sd.re), -ht * sd.im};
        RlComplex pd = {1.0 + (ht * sd.re), ht * sd.im};
        ng = c_mul(ng, pn);
        dg = c_mul(dg, pd);
    }

    RlComplex s_plus_z1 = {sd.re + z1, sd.im};
    RlComplex one_plus_tf_s = {1.0 + (tf * sd.re), tf * sd.im};
    RlComplex h_num = c_mul(ng, s_plus_z1);
    RlComplex h_den = c_mul(dg, c_mul(sd, one_plus_tf_s));
    bool div_ok = true;
    RlComplex h_val = c_div(h_num, h_den, &div_ok);
    if (!div_ok) {
        out_cand->reject_reason = RL_REJECT_INVALID_ANGLE;
        return false;
    }

    /* Resolve a condição de ângulo para z2 */
    double angle_h = atan2(h_val.im, h_val.re);
    double phi_req = wrap_angle_0_2pi(RL_PI - angle_h);
    if (phi_req <= 1e-3 || phi_req >= (RL_PI - 1e-3)) {
        out_cand->reject_reason = RL_REJECT_INVALID_ANGLE;
        return false;
    }

    double sigma_d = -sd.re;
    double omega_d = sd.im;
    double z2 = sigma_d + (omega_d / tan(phi_req));
    out_cand->z2 = z2;

    if (!isfinite(z2) || z2 <= 1e-4) {
        out_cand->reject_reason = RL_REJECT_NEGATIVE_ZERO;
        return false;
    }

    RlComplex s_plus_z2 = {sd.re + z2, sd.im};
    RlComplex l0 = c_mul(h_val, s_plus_z2);
    double l0_mag = c_abs(l0);
    if (l0_mag <= 1e-12) {
        out_cand->reject_reason = RL_REJECT_NEGATIVE_GAINS;
        return false;
    }

    double kc = 1.0 / l0_mag;
    double ki = kc * z1 * z2;
    double kp = (kc * (z1 + z2)) - (ki * tf);
    double kd = kc - (kp * tf);

    out_cand->kc = kc;
    out_cand->kp = kp;
    out_cand->ki = ki;
    out_cand->kd = kd;
    out_cand->phase_error_rad = fabs(wrap_angle_pi(atan2(l0.im, l0.re) - RL_PI));

    if (!isfinite(kp) || !isfinite(ki) || !isfinite(kd) ||
        kp <= 0.0 || ki <= 0.0 || kd < 0.0) {
        out_cand->reject_reason = RL_REJECT_NEGATIVE_GAINS;
        return false;
    }

    RlPoly ng_nc = {0};
    RlPoly dg_dc = {0};
    RlPoly char_poly = {0};
    if (!rl_build_open_loop(plant, z1, z2, tf, pade_order, &ng_nc, &dg_dc) ||
        !rl_poly_add_scaled(&dg_dc, &ng_nc, kc, &char_poly) ||
        !rl_find_roots(&char_poly,
                       out_cand->closed_loop_poles,
                       &out_cand->pole_count,
                       &out_cand->max_residual)) {
        out_cand->reject_reason = RL_REJECT_HIGH_RESIDUAL;
        return false;
    }

    if (out_cand->max_residual > 1e-4) {
        out_cand->reject_reason = RL_REJECT_HIGH_RESIDUAL;
        return false;
    }

    bool stable = true;
    for (uint8_t i = 0; i < out_cand->pole_count; i++) {
        if (out_cand->closed_loop_poles[i].re >= -1e-6) {
            stable = false;
            break;
        }
    }
    out_cand->stable = stable;
    if (!stable) {
        out_cand->reject_reason = RL_REJECT_UNSTABLE_POLES;
        return false;
    }

    out_cand->valid = true;
    out_cand->reject_reason = RL_REJECT_NONE;
    return true;
}

bool rl_design_pid(const FopdtModel *plant,
                   double overshoot_pct,
                   double settling_s,
                   uint8_t pade_order,
                   RlDesignResult *out_result) {
    if (plant == NULL || !plant->valid || out_result == NULL ||
        plant->k_gain <= 0.0 || plant->tau_s <= 0.0) {
        return false;
    }

    *out_result = (RlDesignResult){0};
    out_result->pade_order = (plant->theta_s > 1e-6) ? pade_order : 0U;

    if (!rl_targets_from_specs(overshoot_pct,
                               settling_s,
                               &out_result->zeta,
                               &out_result->omega_n,
                               &out_result->sd)) {
        return false;
    }

    double p_plant = 1.0 / plant->tau_s;
    double wn = out_result->omega_n;
    double sigma_d = -out_result->sd.re;
    const double z1_candidates[5] = {
        0.5 * p_plant,
        p_plant,
        1.2 * sigma_d,
        2.0 * sigma_d,
        3.5 * sigma_d
    };
    const double tf_factors[3] = {0.01 / wn, 0.03 / wn, 0.08 / wn};

    double best_score = DBL_MAX;
    size_t best_idx = 0;
    bool found_valid = false;

    for (size_t iz = 0; iz < 5; iz++) {
        for (size_t itf = 0; itf < 3; itf++) {
            if (out_result->candidate_count >= RL_MAX_CANDIDATES) {
                break;
            }
            double z1 = z1_candidates[iz];
            double tf = tf_factors[itf];
            if (z1 <= 1e-4) {
                z1 = 0.1;
            }
            if (tf < 1e-4) {
                tf = 1e-4;
            }

            RlCandidate cand;
            bool ok = evaluate_candidate_at(plant,
                                            out_result->sd,
                                            z1,
                                            tf,
                                            out_result->pade_order,
                                            &cand);
            size_t idx = out_result->candidate_count++;
            out_result->candidates[idx] = cand;

            if (ok) {
                double score = cand.phase_error_rad + (0.01 * cand.kc);
                if (!found_valid || score < best_score) {
                    best_score = score;
                    best_idx = idx;
                    found_valid = true;
                }
            }
        }
    }

    out_result->has_valid_solution = found_valid;
    out_result->best_index = best_idx;

    if (found_valid) {
        const RlCandidate *best = &out_result->candidates[best_idx];
        if (!rl_build_open_loop(plant,
                                best->z1,
                                best->z2,
                                best->tf,
                                out_result->pade_order,
                                &out_result->ng_nc,
                                &out_result->dg_dc)) {
            return false;
        }
        (void)rl_find_roots(&out_result->dg_dc,
                            out_result->open_loop_poles,
                            &out_result->open_loop_pole_count,
                            NULL);
        (void)rl_find_roots(&out_result->ng_nc,
                            out_result->open_loop_zeros,
                            &out_result->open_loop_zero_count,
                            NULL);

        double kc_max = (best->kc > 0.0) ? (3.0 * best->kc) : 1.0;
        (void)rl_sweep_locus(&out_result->ng_nc,
                             &out_result->dg_dc,
                             kc_max,
                             64U,
                             out_result->branches,
                             &out_result->branch_count);
    }

    return found_valid;
}

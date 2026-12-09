/*
 * Discretização do controlador contínuo por Tustin e execução da equação de diferenças nominal para conferência numérica.
 */
#include "tustin.h"

#include <math.h>
#include <stddef.h>

bool tustin_compute_pid(double kp,
                        double ki,
                        double kd,
                        double tf,
                        double ts,
                        TustinCoeffs *out) {
    if (out == NULL) {
        return false;
    }
    *out = (TustinCoeffs){0};

    if (!isfinite(kp) || !isfinite(ki) || !isfinite(kd) ||
        !isfinite(tf) || !isfinite(ts)) {
        return false;
    }
    if (ts <= 0.0 || tf <= 0.0 || kp < 0.0 || ki < 0.0 || kd < 0.0) {
        return false;
    }

    double a = 2.0 / ts;
    double d = tf * a;
    double norm = 1.0 + d;

    double a1 = (-2.0 * d) / norm;
    double a2 = (d - 1.0) / norm;

    double ki_over_a = ki / a;
    double kd_times_a = kd * a;

    double b0 = ((kp * norm) + (ki_over_a * norm) + kd_times_a) / norm;
    double b1 = ((-2.0 * d * kp) + (2.0 * ki_over_a) - (2.0 * kd_times_a)) / norm;
    double b2 = ((kp * (d - 1.0)) + (ki_over_a * (1.0 - d)) + kd_times_a) / norm;

    if (!isfinite(a1) || !isfinite(a2) ||
        !isfinite(b0) || !isfinite(b1) || !isfinite(b2)) {
        return false;
    }

    out->a1 = a1;
    out->a2 = a2;
    out->b0 = b0;
    out->b1 = b1;
    out->b2 = b2;
    out->ts = ts;
    out->tf = tf;
    out->valid = true;
    return true;
}

bool tustin_compute_pi(double kp, double ki, double ts, TustinCoeffs *out) {
    if (out == NULL) {
        return false;
    }
    *out = (TustinCoeffs){0};

    if (!isfinite(kp) || !isfinite(ki) || !isfinite(ts) ||
        ts <= 0.0 || kp < 0.0 || ki < 0.0) {
        return false;
    }

    double half_ki_ts = 0.5 * ki * ts;
    out->a1 = -1.0;
    out->a2 = 0.0;
    out->b0 = kp + half_ki_ts;
    out->b1 = -kp + half_ki_ts;
    out->b2 = 0.0;
    out->ts = ts;
    out->tf = 0.0;
    out->valid = true;
    return true;
}

void tustin_reset(TustinState *state) {
    if (state == NULL) {
        return;
    }
    state->e1 = 0.0;
    state->e2 = 0.0;
    state->u1 = 0.0;
    state->u2 = 0.0;
}

double tustin_step(TustinState *state, const TustinCoeffs *coeffs, double e) {
    if (state == NULL || coeffs == NULL || !coeffs->valid || !isfinite(e)) {
        return 0.0;
    }

    double u = -(coeffs->a1 * state->u1) - (coeffs->a2 * state->u2) +
               (coeffs->b0 * e) + (coeffs->b1 * state->e1) + (coeffs->b2 * state->e2);
    if (!isfinite(u)) {
        tustin_reset(state);
        return 0.0;
    }

    state->u2 = state->u1;
    state->u1 = u;
    state->e2 = state->e1;
    state->e1 = e;
    return u;
}

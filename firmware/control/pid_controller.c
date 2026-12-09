/*
 * PID posicional com derivada na medição, transferência suave para malha fechada, saturação e anti-windup por realimentação do erro de atuação.
 */
#include "pid_controller.h"

#include <math.h>
#include <stddef.h>

static double clamp_val(double value, double lo, double hi) {
    if (value < lo) {
        return lo;
    }
    if (value > hi) {
        return hi;
    }
    return value;
}

bool pid_params_valid(const PidParams *params) {
    if (params == NULL) {
        return false;
    }
    if (!isfinite(params->kp) || !isfinite(params->ki) || !isfinite(params->kd) ||
        !isfinite(params->tf) || !isfinite(params->kaw) || !isfinite(params->ts) ||
        !isfinite(params->u_min) || !isfinite(params->u_max) || !isfinite(params->u_bias)) {
        return false;
    }
    if (params->ts <= 0.0 || params->u_max < params->u_min) {
        return false;
    }
    if (params->kp < 0.0 || params->ki < 0.0 || params->kd < 0.0 ||
        params->tf < 0.0 || params->kaw < 0.0) {
        return false;
    }
    if (params->kd > 0.0 && params->tf <= 0.0) {
        return false;
    }
    return true;
}

void pid_reset(PidState *state) {
    if (state == NULL) {
        return;
    }
    state->e_prev = 0.0;
    state->y_prev = 0.0;
    state->integral = 0.0;
    state->d_prev = 0.0;
    state->initialized = false;
}

bool pid_init_bumpless(PidState *state,
                       const PidParams *params,
                       double y,
                       double u_current,
                       double e_current) {
    if (state == NULL || !pid_params_valid(params) ||
        !isfinite(y) || !isfinite(u_current) || !isfinite(e_current)) {
        return false;
    }
    double u_clamped = clamp_val(u_current, params->u_min, params->u_max);
    state->e_prev = e_current;
    state->y_prev = y;
    state->d_prev = 0.0;
    state->integral = u_clamped - params->u_bias - (params->kp * e_current);
    state->initialized = true;
    return true;
}

PidOutput pid_step(PidState *state, const PidParams *params, double r, double y) {
    PidOutput out = {0};

    if (state == NULL || !pid_params_valid(params) || !isfinite(r) || !isfinite(y)) {
        if (params != NULL && isfinite(params->u_min) && isfinite(params->u_max) &&
            params->u_max >= params->u_min) {
            out.u = clamp_val(0.0, params->u_min, params->u_max);
        }
        out.valid = false;
        return out;
    }

    double e = r - y;
    if (!state->initialized) {
        state->e_prev = e;
        state->y_prev = y;
        state->d_prev = 0.0;
        state->initialized = true;
    }

    double p_term = params->kp * e;
    double i_candidate = state->integral + (0.5 * params->ki * params->ts * (e + state->e_prev));

    double d_term = 0.0;
    if (params->kd > 0.0) {
        double a = 2.0 / params->ts;
        double d = params->tf * a;
        double denom = d + 1.0;
        d_term = ((d - 1.0) / denom) * state->d_prev -
                 ((params->kd * a) / denom) * (y - state->y_prev);
    }

    double u_raw = params->u_bias + p_term + i_candidate + d_term;
    if (!isfinite(u_raw)) {
        pid_reset(state);
        out.u = clamp_val(0.0, params->u_min, params->u_max);
        out.valid = false;
        return out;
    }

    double u = clamp_val(u_raw, params->u_min, params->u_max);
    bool saturated = (u != u_raw);

    double next_integral = i_candidate + (params->kaw * params->ts * (u - u_raw));
    if (!isfinite(next_integral)) {
        pid_reset(state);
        out.u = clamp_val(0.0, params->u_min, params->u_max);
        out.valid = false;
        return out;
    }

    state->integral = next_integral;
    state->e_prev = e;
    state->y_prev = y;
    state->d_prev = d_term;

    out.p_term = p_term;
    out.i_term = next_integral;
    out.d_term = d_term;
    out.u_raw = u_raw;
    out.u = u;
    out.saturated = saturated;
    out.valid = true;
    return out;
}

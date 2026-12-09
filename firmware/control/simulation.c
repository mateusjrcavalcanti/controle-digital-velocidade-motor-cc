/*
 * Simulações contínua e discreta da planta identificada.
 * Todas as séries produzidas aqui são simuladas e nunca devem ser confundidas com medição do sensor.
 */
#include "simulation.h"

#include <math.h>
#include <string.h>

#define SIM_DELAY_BUF_MAX 256U

static double clamp_sim(double v, double lo, double hi) {
    if (v < lo) {
        return lo;
    }
    if (v > hi) {
        return hi;
    }
    return v;
}

static double eval_disturbance(const SimConfig *cfg, double t_s) {
    if (cfg->disturbance_duration_s <= 0.0) {
        return 0.0;
    }
    if (t_s >= cfg->disturbance_time_s &&
        t_s < (cfg->disturbance_time_s + cfg->disturbance_duration_s)) {
        return cfg->disturbance_duty;
    }
    return 0.0;
}

static double lookup_delayed_u(const double *u_hist,
                               size_t current_idx,
                               size_t delay_steps,
                               double u_default) {
    if (current_idx < delay_steps) {
        return u_default;
    }
    return u_hist[current_idx - delay_steps];
}

static bool validate_sim_inputs(const FopdtModel *plant, const SimConfig *cfg) {
    if (plant == NULL || !plant->valid || cfg == NULL) {
        return false;
    }
    if (!isfinite(cfg->duration_s) || !isfinite(cfg->step_time_s) ||
        !isfinite(cfg->initial_ref_rpm) || !isfinite(cfg->step_ref_rpm) ||
        !isfinite(cfg->disturbance_time_s) || !isfinite(cfg->disturbance_duration_s) ||
        !isfinite(cfg->disturbance_duty) || !isfinite(cfg->dt_s)) {
        return false;
    }
    if (cfg->duration_s <= 0.0 || cfg->dt_s <= 0.0) {
        return false;
    }
    size_t steps = (size_t)(cfg->duration_s / cfg->dt_s) + 1U;
    return steps >= 2U && steps <= SIM_MAX_POINTS;
}

bool sim_run_open_loop_continuous(const FopdtModel *plant,
                                  const SimConfig *cfg,
                                  double u0,
                                  double u1,
                                  SimResult *out) {
    if (out == NULL || !validate_sim_inputs(plant, cfg) ||
        !isfinite(u0) || !isfinite(u1)) {
        return false;
    }

    *out = (SimResult){0};
    out->is_simulated = true;

    size_t n = (size_t)(cfg->duration_s / cfg->dt_s) + 1U;
    double y = plant->y0;
    double dt = cfg->dt_s;
    size_t delay_steps = (size_t)llround(plant->theta_s / dt);

    for (size_t k = 0; k < n; k++) {
        double t = (double)k * dt;
        double u_cmd = (t >= cfg->step_time_s) ? u1 : u0;
        double d_dist = eval_disturbance(cfg, t);
        double u_app = clamp_sim(u_cmd + d_dist, 0.0, 1.0);

        out->t_s[k] = t;
        out->r_rpm[k] = plant->y0 + (plant->k_gain * (u_cmd - plant->u0));
        out->y_rpm[k] = y;
        out->u_controller[k] = u_cmd;
        out->d_dist[k] = d_dist;
        out->u_applied[k] = u_app;

        if (k + 1U < n) {
            double u_del = lookup_delayed_u(out->u_applied, k, delay_steps, u0);
            double u_eq = plant->y0 + (plant->k_gain * (u_del - plant->u0));
            double k1 = (u_eq - y) / plant->tau_s;
            double k2 = (u_eq - (y + (0.5 * dt * k1))) / plant->tau_s;
            double k3 = (u_eq - (y + (0.5 * dt * k2))) / plant->tau_s;
            double k4 = (u_eq - (y + (dt * k3))) / plant->tau_s;
            y += (dt / 6.0) * (k1 + (2.0 * k2) + (2.0 * k3) + k4);
        }
    }

    out->count = n;
    double y_target = plant->y0 + (plant->k_gain * (u1 - plant->u0));
    out->valid = id_compute_step_metrics(out->t_s,
                                         out->y_rpm,
                                         n,
                                         cfg->step_time_s,
                                         plant->y0,
                                         y_target,
                                         &out->metrics);
    return out->valid;
}

bool sim_run_closed_loop_continuous(const FopdtModel *plant,
                                    const PidParams *pid,
                                    const SimConfig *cfg,
                                    SimResult *out) {
    if (out == NULL || !validate_sim_inputs(plant, cfg) || !pid_params_valid(pid)) {
        return false;
    }

    *out = (SimResult){0};
    out->is_simulated = true;

    size_t n = (size_t)(cfg->duration_s / cfg->dt_s) + 1U;
    double dt = cfg->dt_s;
    size_t delay_steps = (size_t)llround(plant->theta_s / dt);

    double y = cfg->initial_ref_rpm;
    double i_state = pid->u_bias;
    double xd_state = 0.0; /* Estado do filtro derivativo: D = (Kd/Tf)*(xd - y) */
    double u_eq_init = plant->u0 + ((y - plant->y0) / plant->k_gain);
    i_state = clamp_sim(u_eq_init, pid->u_min, pid->u_max);
    if (pid->kd > 0.0 && pid->tf > 0.0) {
        xd_state = y;
    }

    for (size_t k = 0; k < n; k++) {
        double t = (double)k * dt;
        double ref = (t >= cfg->step_time_s) ? cfg->step_ref_rpm : cfg->initial_ref_rpm;
        double e = ref - y;
        double p_term = pid->kp * e;
        double d_term = (pid->kd > 0.0 && pid->tf > 0.0)
                            ? ((pid->kd / pid->tf) * (xd_state - y))
                            : 0.0;
        double u_raw = p_term + i_state + d_term;
        double u_ctrl = clamp_sim(u_raw, pid->u_min, pid->u_max);
        double d_dist = eval_disturbance(cfg, t);
        double u_app = clamp_sim(u_ctrl + d_dist, pid->u_min, pid->u_max);

        out->t_s[k] = t;
        out->r_rpm[k] = ref;
        out->y_rpm[k] = y;
        out->u_controller[k] = u_ctrl;
        out->d_dist[k] = d_dist;
        out->u_applied[k] = u_app;

        if (k + 1U < n) {
            double u_del = lookup_delayed_u(out->u_applied, k, delay_steps, u_eq_init);
            double y_ss = plant->y0 + (plant->k_gain * (u_del - plant->u0));

            double di = (pid->ki * e) + (pid->kaw * (u_ctrl - u_raw));
            double dxd = (pid->tf > 0.0) ? ((y - xd_state) / pid->tf) : 0.0;

            double k1 = (y_ss - y) / plant->tau_s;
            double k2 = (y_ss - (y + (0.5 * dt * k1))) / plant->tau_s;
            double k3 = (y_ss - (y + (0.5 * dt * k2))) / plant->tau_s;
            double k4 = (y_ss - (y + (dt * k3))) / plant->tau_s;

            y += (dt / 6.0) * (k1 + (2.0 * k2) + (2.0 * k3) + k4);
            i_state += dt * di;
            xd_state += dt * dxd;
        }
    }

    out->count = n;
    out->valid = id_compute_step_metrics(out->t_s,
                                         out->y_rpm,
                                         n,
                                         cfg->step_time_s,
                                         cfg->initial_ref_rpm,
                                         cfg->step_ref_rpm,
                                         &out->metrics);
    return out->valid;
}

bool sim_run_closed_loop_discrete(const FopdtModel *plant,
                                  const PidParams *pid,
                                  const SimConfig *cfg,
                                  SimResult *out) {
    if (out == NULL || !validate_sim_inputs(plant, cfg) || !pid_params_valid(pid)) {
        return false;
    }

    *out = (SimResult){0};
    out->is_simulated = true;

    double ts = pid->ts;
    size_t n = (size_t)(cfg->duration_s / ts) + 1U;
    if (n < 2U || n > SIM_MAX_POINTS) {
        return false;
    }

    /* Discretização da planta por retenção de ordem zero */
    double a_p = exp(-ts / plant->tau_s);
    double b_p = plant->k_gain * (1.0 - a_p);
    size_t delay_steps = (size_t)llround(plant->theta_s / ts);
    if (delay_steps >= SIM_DELAY_BUF_MAX) {
        delay_steps = SIM_DELAY_BUF_MAX - 1U;
    }

    double y = cfg->initial_ref_rpm;
    double u_eq_init = plant->u0 + ((y - plant->y0) / plant->k_gain);
    u_eq_init = clamp_sim(u_eq_init, pid->u_min, pid->u_max);

    PidState pid_state;
    if (!pid_init_bumpless(&pid_state, pid, y, u_eq_init, 0.0)) {
        return false;
    }

    for (size_t k = 0; k < n; k++) {
        double t = (double)k * ts;
        double ref = (t >= cfg->step_time_s) ? cfg->step_ref_rpm : cfg->initial_ref_rpm;

        PidOutput pout = pid_step(&pid_state, pid, ref, y);
        if (!pout.valid) {
            return false;
        }
        double d_dist = eval_disturbance(cfg, t);
        double u_app = clamp_sim(pout.u + d_dist, pid->u_min, pid->u_max);

        out->t_s[k] = t;
        out->r_rpm[k] = ref;
        out->y_rpm[k] = y;
        out->u_controller[k] = pout.u;
        out->d_dist[k] = d_dist;
        out->u_applied[k] = u_app;

        if (k + 1U < n) {
            double u_del = lookup_delayed_u(out->u_applied, k, delay_steps, u_eq_init);
            double y_dev = y - plant->y0;
            y_dev = (a_p * y_dev) + (b_p * (u_del - plant->u0));
            y = plant->y0 + y_dev;
        }
    }

    out->count = n;
    out->valid = id_compute_step_metrics(out->t_s,
                                         out->y_rpm,
                                         n,
                                         cfg->step_time_s,
                                         cfg->initial_ref_rpm,
                                         cfg->step_ref_rpm,
                                         &out->metrics);
    return out->valid;
}

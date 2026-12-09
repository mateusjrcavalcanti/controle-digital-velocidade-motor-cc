#ifndef FIRMWARE_MATH_SIMULATION_H
#define FIRMWARE_MATH_SIMULATION_H

/* Simulações do modelo identificado. Resultados ficam em vetores de tamanho
 * fixo; count informa quantos pontos foram realmente preenchidos. */

#include "identification.h"
#include "pid_controller.h"

#include <stdbool.h>
#include <stddef.h>

#define SIM_MAX_POINTS 512U

typedef struct {
    double duration_s;
    double step_time_s;
    double initial_ref_rpm;
    double step_ref_rpm;
    double disturbance_time_s;
    double disturbance_duration_s;
    double disturbance_duty;
    double dt_s;
} SimConfig;

typedef struct {
    double t_s[SIM_MAX_POINTS];
    double r_rpm[SIM_MAX_POINTS];
    double y_rpm[SIM_MAX_POINTS];
    double u_controller[SIM_MAX_POINTS];
    double d_dist[SIM_MAX_POINTS];
    double u_applied[SIM_MAX_POINTS];
    size_t count;
    IdMetrics metrics;
    bool is_simulated;
    bool valid;
} SimResult;

bool sim_run_open_loop_continuous(const FopdtModel *plant,
                                  const SimConfig *cfg,
                                  double u0,
                                  double u1,
                                  SimResult *out);

bool sim_run_closed_loop_continuous(const FopdtModel *plant,
                                    const PidParams *pid,
                                    const SimConfig *cfg,
                                    SimResult *out);

bool sim_run_closed_loop_discrete(const FopdtModel *plant,
                                  const PidParams *pid,
                                  const SimConfig *cfg,
                                  SimResult *out);

#endif /* FIRMWARE_MATH_SIMULATION_H */

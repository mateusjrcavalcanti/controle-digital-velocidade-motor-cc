#ifndef FIRMWARE_MATH_IDENTIFICATION_H
#define FIRMWARE_MATH_IDENTIFICATION_H

/* Identificação de planta de primeira ordem com atraso (FOPDT).
 * Amostras usam segundos, duty aplicado e velocidade em RPM. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ID_MAX_SAMPLES 2048U

typedef struct {
    double t_s; /* Tempo monotônico relativo ao início da coleta, em segundos. */
    double u;   /* Duty realmente aplicado, de 0 a 1. */
    double y;   /* Velocidade medida, em RPM. */
} IdSample;

typedef struct {
    double k_gain;  /* Ganho estático em RPM por unidade de duty. */
    double tau_s;   /* Constante de tempo, em segundos. */
    double theta_s; /* Atraso, em segundos. */
    double u0;
    double u1;
    double y0;
    double yf;
    bool valid;
} FopdtModel;

typedef struct {
    double rmse;
    double mae;
    double bias;
    double iae;
    double ise;
    double rise_time_10_90_s;
    double settling_time_2pct_s;
    double overshoot_pct;
    double max_drop;
    double recovery_time_s;
    bool settled;
    bool valid;
} IdMetrics;

typedef struct {
    double step_time_s;
    double pre_window_s;
    double steady_window_s;
    double tau_min_s;
    double tau_max_s;
    double theta_max_s;
    uint32_t max_iterations;
} IdFitOptions;

double id_predict_fopdt(const FopdtModel *model, double t_rel_s);

bool id_compute_prediction_metrics(const IdSample *samples,
                                   size_t count,
                                   const FopdtModel *model,
                                   double step_time_s,
                                   IdMetrics *out);

bool id_compute_input_prediction_metrics(const IdSample *samples,
                                         size_t count,
                                         const FopdtModel *model,
                                         double step_time_s,
                                         IdMetrics *out);

bool id_compute_step_metrics(const double *t_s,
                             const double *y,
                             size_t count,
                             double step_time_s,
                             double y0,
                             double target_y,
                             IdMetrics *out);

bool id_fit_fopdt(const IdSample *samples,
                  size_t count,
                  const IdFitOptions *opts,
                  FopdtModel *out_model,
                  IdMetrics *out_metrics,
                  uint32_t *out_iterations);

#endif /* FIRMWARE_MATH_IDENTIFICATION_H */

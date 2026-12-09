#ifndef FIRMWARE_MATH_PID_CONTROLLER_H
#define FIRMWARE_MATH_PID_CONTROLLER_H

/* PID discreto: entrada em RPM, saída e limites em duty;
 * tempos em segundos e ganhos nas unidades correspondentes. O estado deve ser inicializado antes de pid_step. */

#include <stdbool.h>

typedef struct {
    double kp;
    double ki;
    double kd;
    double tf;
    double kaw;
    double ts;
    double u_min;
    double u_max;
    double u_bias;
} PidParams;

typedef struct {
    double e_prev;
    double y_prev;
    double integral;
    double d_prev;
    bool initialized;
} PidState;

typedef struct {
    double p_term;
    double i_term;
    double d_term;
    double u_raw;
    double u;
    bool saturated;
    bool valid;
} PidOutput;

bool pid_params_valid(const PidParams *params);
void pid_reset(PidState *state);
bool pid_init_bumpless(PidState *state,
                       const PidParams *params,
                       double y,
                       double u_current,
                       double e_current);
PidOutput pid_step(PidState *state, const PidParams *params, double r, double y);

#endif /* FIRMWARE_MATH_PID_CONTROLLER_H */

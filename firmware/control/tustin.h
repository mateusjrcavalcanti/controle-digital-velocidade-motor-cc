#ifndef FIRMWARE_MATH_TUSTIN_H
#define FIRMWARE_MATH_TUSTIN_H

#include <stdbool.h>

typedef struct {
    double a1;
    double a2;
    double b0;
    double b1;
    double b2;
    double ts;
    double tf;
    bool valid;
} TustinCoeffs;

typedef struct {
    double e1;
    double e2;
    double u1;
    double u2;
} TustinState;

bool tustin_compute_pid(double kp,
                        double ki,
                        double kd,
                        double tf,
                        double ts,
                        TustinCoeffs *out);

bool tustin_compute_pi(double kp, double ki, double ts, TustinCoeffs *out);

void tustin_reset(TustinState *state);
double tustin_step(TustinState *state, const TustinCoeffs *coeffs, double e);

#endif /* FIRMWARE_MATH_TUSTIN_H */

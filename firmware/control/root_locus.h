#ifndef FIRMWARE_MATH_ROOT_LOCUS_H
#define FIRMWARE_MATH_ROOT_LOCUS_H

/* Projeto por lugar das raízes. Polinômios usam potências crescentes;
 * candidatos rejeitados preservam o motivo para diagnóstico. */

#include "identification.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RL_MAX_DEGREE 8U
#define RL_MAX_GAINS 256U
#define RL_MAX_CANDIDATES 16U

typedef struct {
    double re;
    double im;
} RlComplex;

/* Polinômio em potências crescentes: coeffs[0] + coeffs[1]*s + ... */
typedef struct {
    double coeffs[RL_MAX_DEGREE + 1U];
    uint8_t degree;
} RlPoly;

typedef enum {
    RL_REJECT_NONE = 0,
    RL_REJECT_INVALID_ANGLE,
    RL_REJECT_NEGATIVE_ZERO,
    RL_REJECT_NEGATIVE_GAINS,
    RL_REJECT_UNSTABLE_POLES,
    RL_REJECT_HIGH_RESIDUAL
} RlRejectReason;

typedef struct {
    double kc;
    RlComplex poles[RL_MAX_DEGREE];
    uint8_t pole_count;
    double max_residual;
} RlBranchPoint;

typedef struct {
    double kc;
    double z1;
    double z2;
    double tf;
    double kp;
    double ki;
    double kd;
    RlComplex sd;
    RlComplex closed_loop_poles[RL_MAX_DEGREE];
    uint8_t pole_count;
    double phase_error_rad;
    double max_residual;
    bool stable;
    bool valid;
    RlRejectReason reject_reason;
} RlCandidate;

typedef struct {
    RlComplex open_loop_poles[RL_MAX_DEGREE];
    uint8_t open_loop_pole_count;
    RlComplex open_loop_zeros[RL_MAX_DEGREE];
    uint8_t open_loop_zero_count;
    RlPoly dg_dc;
    RlPoly ng_nc;
    RlBranchPoint branches[RL_MAX_GAINS];
    size_t branch_count;
    RlCandidate candidates[RL_MAX_CANDIDATES];
    size_t candidate_count;
    size_t best_index;
    bool has_valid_solution;
    uint8_t pade_order;
    double zeta;
    double omega_n;
    RlComplex sd;
} RlDesignResult;

RlComplex rl_poly_eval(const RlPoly *poly, RlComplex s);
bool rl_poly_mul(const RlPoly *a, const RlPoly *b, RlPoly *out);
bool rl_poly_add_scaled(const RlPoly *a, const RlPoly *b, double scale_b, RlPoly *out);

bool rl_find_roots(const RlPoly *poly,
                   RlComplex *out_roots,
                   uint8_t *out_count,
                   double *out_max_residual);

bool rl_targets_from_specs(double overshoot_pct,
                           double settling_s,
                           double *out_zeta,
                           double *out_omega_n,
                           RlComplex *out_sd);

bool rl_build_open_loop(const FopdtModel *plant,
                        double z1,
                        double z2,
                        double tf,
                        uint8_t pade_order,
                        RlPoly *out_ng_nc,
                        RlPoly *out_dg_dc);

bool rl_sweep_locus(const RlPoly *ng_nc,
                    const RlPoly *dg_dc,
                    double kc_max,
                    size_t num_points,
                    RlBranchPoint *out_branches,
                    size_t *out_count);

bool rl_design_pid(const FopdtModel *plant,
                   double overshoot_pct,
                   double settling_s,
                   uint8_t pade_order,
                   RlDesignResult *out_result);

#endif /* FIRMWARE_MATH_ROOT_LOCUS_H */

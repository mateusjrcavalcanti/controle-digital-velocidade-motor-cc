/*
 * Conversão das bordas capturadas pelo TIM2 em RPM.
 * A subtração modular trata o estouro do contador; bordas muito próximas são descartadas como ruído.
 */
#include "encoder.h"

#include <math.h>
#include <stddef.h>

void encoder_init(EncoderState *state) {
    if (state == NULL) {
        return;
    }
    *state = (EncoderState){0};
}

bool encoder_config_valid(const EncoderConfig *cfg) {
    if (cfg == NULL) {
        return false;
    }
    if (cfg->ppr == 0U || cfg->timer_freq_hz == 0U || cfg->timeout_us == 0U) {
        return false;
    }
    if (!isfinite(cfg->iir_alpha) || cfg->iir_alpha <= 0.0f || cfg->iir_alpha > 1.0f) {
        return false;
    }
    return true;
}

void encoder_on_ic_edge(EncoderState *state,
                        const EncoderConfig *cfg,
                        uint32_t timer_ticks_u32,
                        uint64_t now_us) {
    if (state == NULL || !encoder_config_valid(cfg)) {
        return;
    }

    if (!state->has_first_edge) {
        state->has_first_edge = true;
        state->last_edge_ticks = timer_ticks_u32;
        state->last_edge_time_us = now_us;
        state->pulse_count++;
        state->rpm_valid = false;
        return;
    }

    /* A subtração modular em uint32 trata o estouro do temporizador */
    uint32_t delta = timer_ticks_u32 - state->last_edge_ticks;
    if (delta == 0U || delta < cfg->min_delta_ticks) {
        /* Rejeita pulsos espúrios sem alterar o período válido anterior */
        return;
    }

    float rpm = (60.0f * (float)cfg->timer_freq_hz) /
                ((float)cfg->ppr * (float)delta);
    if (!isfinite(rpm)) {
        return;
    }

    state->last_edge_ticks = timer_ticks_u32;
    state->last_edge_time_us = now_us;
    state->last_delta_ticks = delta;
    state->pulse_count++;
    state->rpm_raw = rpm;

    if (!state->rpm_valid) {
        state->rpm_filtered = rpm;
    } else {
        state->rpm_filtered = (cfg->iir_alpha * rpm) +
                              ((1.0f - cfg->iir_alpha) * state->rpm_filtered);
    }
    state->rpm_valid = true;
}

EncoderSample encoder_sample(EncoderState *state,
                             const EncoderConfig *cfg,
                             uint64_t now_us) {
    EncoderSample out = {0};
    if (state == NULL || !encoder_config_valid(cfg)) {
        return out;
    }

    if (!state->has_first_edge) {
        out.pulse_count = state->pulse_count;
        out.rpm_valid = false;
        return out;
    }

    uint64_t age64 = (now_us >= state->last_edge_time_us)
                         ? (now_us - state->last_edge_time_us)
                         : 0ULL;
    uint32_t age_u32 = (age64 > UINT32_MAX) ? UINT32_MAX : (uint32_t)age64;

    if (age64 > (uint64_t)cfg->timeout_us) {
        state->rpm_raw = 0.0f;
        state->rpm_filtered = 0.0f;
        state->rpm_valid = false;
    }

    out.rpm_raw = state->rpm_raw;
    out.rpm_filtered = state->rpm_filtered;
    out.pulse_age_us = age_u32;
    out.pulse_count = state->pulse_count;
    out.rpm_valid = state->rpm_valid;
    return out;
}

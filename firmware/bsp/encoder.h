#ifndef FIRMWARE_APP_ENCODER_H
#define FIRMWARE_APP_ENCODER_H

/* Estimador do sensor óptico. Ticks são capturas do contador livre;
 * o tempo em microssegundos serve para detectar ausência de pulsos. */

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t ppr;
    uint32_t timer_freq_hz;
    uint32_t min_delta_ticks;
    uint32_t timeout_us;
    float iir_alpha;
} EncoderConfig;

typedef struct {
    uint32_t last_edge_ticks;
    uint64_t last_edge_time_us;
    uint32_t last_delta_ticks;
    uint32_t pulse_count;
    float rpm_raw;
    float rpm_filtered;
    bool has_first_edge;
    bool rpm_valid;
} EncoderState;

typedef struct {
    float rpm_raw;
    float rpm_filtered;
    uint32_t pulse_age_us;
    uint32_t pulse_count;
    bool rpm_valid;
} EncoderSample;

void encoder_init(EncoderState *state);
bool encoder_config_valid(const EncoderConfig *cfg);
void encoder_on_ic_edge(EncoderState *state,
                        const EncoderConfig *cfg,
                        uint32_t timer_ticks_u32,
                        uint64_t now_us);
EncoderSample encoder_sample(EncoderState *state,
                             const EncoderConfig *cfg,
                             uint64_t now_us);

#endif /* FIRMWARE_APP_ENCODER_H */

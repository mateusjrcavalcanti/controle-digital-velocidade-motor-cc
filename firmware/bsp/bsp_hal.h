#ifndef FIRMWARE_APP_BOARD_HAL_H
#define FIRMWARE_APP_BOARD_HAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Fronteira entre a lógica testável no computador e os periféricos da placa.
 * PA2 gera PWM, PA1 habilita a ponte e PA0 recebe o sensor óptico.
 * O retorno de tx_line indica se o quadro entrou no buffer USB sem bloqueio.
 */
typedef struct {
    void *ctx;
    void (*set_pwm_duty)(void *ctx, float duty_0_to_1);
    void (*set_bridge_enable)(void *ctx, bool enable);
    void (*force_safe_outputs)(void *ctx);
    uint64_t (*get_time_us)(void *ctx);
    bool (*tx_line)(void *ctx, const char *line, size_t len);
} BoardHal;

#endif /* FIRMWARE_APP_BOARD_HAL_H */

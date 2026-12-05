#ifndef FIRMWARE_APP_BOARD_HAL_H
#define FIRMWARE_APP_BOARD_HAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Hardware boundary for WeAct Studio STM32H723VGT6 + PICDEM DM163029:
 * - PA2 (A2): TIM15_CH1 AF4 PWM -> BC547 N2 converter -> J1 N2
 * - PA1 (A1): GPIO Output        -> BC547 P1 converter -> J1 P1
 * - PA0 (A0): TIM2_CH1  AF1 IC   <- J7 optical sensor (32-bit @ 1 MHz)
 * - TIM6    : Periodic 20 ms (50 Hz) control tick
 * - USB FS CDC: JSON Lines serial telemetry & command interface
 */
typedef struct {
    void *ctx;
    void (*set_pwm_duty)(void *ctx, float duty_0_to_1);
    void (*set_bridge_enable)(void *ctx, bool enable);
    void (*force_safe_outputs)(void *ctx);
    uint64_t (*get_time_us)(void *ctx);
    bool (*tx_line)(void *ctx, const char *line, size_t len);
    void (*watchdog_feed)(void *ctx);
    bool (*pwm_is_enabled)(void *ctx);
} BoardHal;

#endif /* FIRMWARE_APP_BOARD_HAL_H */

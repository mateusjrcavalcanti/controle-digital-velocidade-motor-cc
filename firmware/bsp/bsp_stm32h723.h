#ifndef FIRMWARE_BSP_STM32H723_H
#define FIRMWARE_BSP_STM32H723_H

#include "bsp_hal.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Alvo  : WeAct Studio STM32H723VGT6 (STM32H723VGT6, LQFP100)
 * Depuração opcional: ST-LINK/V2 (A 2017 06), conector JTAG/SWD de 20 pinos.
 *
 * Pinos definitivos (4 conexões para PICDEM DM163029):
 *   PA2 (A2) -> TIM15_CH1 AF4 (PWM 1 kHz -> conversor BC547 N2 -> J1 N2)
 *   PA1 (A1) -> saída GPIO    (Controle  -> conversor BC547 P1 -> J1 P1)
 *   PA0 (A0) -> TIM2_CH1  AF1 (IC 1 MHz  <- sensor óptico J7)
 *   GND      -> Referência comum
 */
bool stm32h723_calc_pwm_params(uint32_t f_tim_hz,
                               uint32_t target_f_pwm_hz,
                               uint32_t *out_psc,
                               uint32_t *out_arr);

bool stm32h723_calc_counter_psc(uint32_t f_tim_hz,
                                uint32_t target_f_count_hz,
                                uint32_t *out_psc);

void bsp_stm32h723_init_hw(void);
void bsp_stm32h723_bind_hal(BoardHal *hal);
void bsp_stm32h723_emergency_safe(void);
void bsp_stm32h723_led_toggle(void);
uint32_t bsp_stm32h723_millis(void);

bool bsp_stm32h723_consume_ctrl_tick(void);
bool bsp_stm32h723_take_ctrl_overrun(void);
bool bsp_stm32h723_pop_ic_edge(uint32_t *out_ticks);
bool bsp_stm32h723_poll_rx_line(char *out_buf, size_t cap, size_t *out_len);

#endif /* FIRMWARE_BSP_STM32H723_H */

#ifndef FIRMWARE_CORE_BOARD_CONFIG_H
#define FIRMWARE_CORE_BOARD_CONFIG_H

/*
 * Configuração consolidada da placa WeAct Studio STM32H723VGT6 + PICDEM DM163029.
 * Clock seguro padrão: HSI interno de 64 MHz (sem dependência de cristal externo).
 */
#define BOARD_SYSCLK_HZ      64000000UL
#define BOARD_TIM_CLK_HZ     64000000UL
#define BOARD_PWM_FREQ_HZ    1000UL      /* TIM15_CH1 em PA2 (AF4) */
#define BOARD_IC_FREQ_HZ     1000000UL   /* TIM2_CH1 em PA0 (AF1), 1 us/tick */
#define BOARD_CTRL_FREQ_HZ   50UL        /* TIM6: período de controle de 20 ms */
#define BOARD_TELEM_PERIOD_MS 50UL       /* 20 Hz */
#define BOARD_USART_BAUD     115200UL    /* USART1: PA9 (TX) / PA10 (RX), AF7 */

/* Mapeamento de pinos */
#define PIN_ENCODER_PA0      0U          /* TIM2_CH1  AF1 */
#define PIN_BRIDGE_EN_PA1    1U          /* GPIO output (estado seguro LOW no boot) */
#define PIN_PWM_PA2          2U          /* TIM15_CH1 AF4 */
#define PIN_USART1_TX_PA9    9U          /* AF7 */
#define PIN_USART1_RX_PA10   10U         /* AF7 */
#define PIN_LED_PE3          3U          /* LED azul da WeAct Studio */

#endif /* FIRMWARE_CORE_BOARD_CONFIG_H */

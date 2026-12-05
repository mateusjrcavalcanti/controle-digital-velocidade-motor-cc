#include "bsp_stm32h723.h"

#include <stddef.h>

#ifdef TARGET_STM32H723
#include "board_config.h"
#include "stm32h723_regs.h"
#include "usb_cdc.h"
#endif

typedef struct {
    bool pwm_enabled;
    float last_duty;
    bool bridge_enabled;
} Stm32HalState;

static Stm32HalState g_hal_state = {0};

bool stm32h723_calc_pwm_params(uint32_t f_tim_hz,
                               uint32_t target_f_pwm_hz,
                               uint32_t *out_psc,
                               uint32_t *out_arr) {
    if (out_psc == NULL || out_arr == NULL || f_tim_hz == 0U || target_f_pwm_hz == 0U) {
        return false;
    }

    uint32_t total_div = f_tim_hz / target_f_pwm_hz;
    if (total_div < 2U) {
        return false;
    }

    uint32_t psc = 0U;
    uint32_t arr = total_div - 1U;
    while (arr > 65535U && psc < 65535U) {
        psc++;
        arr = total_div / (psc + 1U);
        if (arr > 0U) {
            arr -= 1U;
        }
    }
    if (arr > 65535U || arr == 0U) {
        return false;
    }

    *out_psc = psc;
    *out_arr = arr;
    return true;
}

bool stm32h723_calc_counter_psc(uint32_t f_tim_hz,
                                uint32_t target_f_count_hz,
                                uint32_t *out_psc) {
    if (out_psc == NULL || f_tim_hz == 0U || target_f_count_hz == 0U ||
        f_tim_hz < target_f_count_hz) {
        return false;
    }
    uint32_t div = f_tim_hz / target_f_count_hz;
    if (div == 0U || div - 1U > 65535U) {
        return false;
    }
    *out_psc = div - 1U;
    return true;
}

#ifdef TARGET_STM32H723

#define RX_RING_SIZE 2048U
#define IC_RING_SIZE 64U

static volatile uint32_t g_ms_ticks = 0U;
static volatile uint8_t g_ctrl_tick_pending = 0U;

static volatile uint8_t g_rx_ring[RX_RING_SIZE];
static volatile uint16_t g_rx_head = 0U;
static volatile uint16_t g_rx_tail = 0U;

static volatile uint32_t g_ic_ring[IC_RING_SIZE];
static volatile uint8_t g_ic_head = 0U;
static volatile uint8_t g_ic_tail = 0U;

static size_t g_line_pos = 0U;
static char g_line_accum[1025];

static void gpio_set_output(GPIO_TypeDef *port, uint32_t pin, bool initial_high) {
    port->BSRR = initial_high ? (1UL << pin) : (1UL << (pin + 16U));
    port->MODER = (port->MODER & ~(3UL << (pin * 2U))) | (1UL << (pin * 2U));
    port->OTYPER &= ~(1UL << pin);
    port->PUPDR &= ~(3UL << (pin * 2U));
}

static void gpio_set_af(GPIO_TypeDef *port, uint32_t pin, uint32_t af, uint32_t pupd) {
    port->MODER = (port->MODER & ~(3UL << (pin * 2U))) | (2UL << (pin * 2U));
    port->OTYPER &= ~(1UL << pin);
    port->OSPEEDR = (port->OSPEEDR & ~(3UL << (pin * 2U))) | (2UL << (pin * 2U));
    port->PUPDR = (port->PUPDR & ~(3UL << (pin * 2U))) | ((pupd & 3UL) << (pin * 2U));
    if (pin < 8U) {
        uint32_t shift = pin * 4U;
        port->AFRL = (port->AFRL & ~(0xFUL << shift)) | ((af & 0xFUL) << shift);
    } else {
        uint32_t shift = (pin - 8U) * 4U;
        port->AFRH = (port->AFRH & ~(0xFUL << shift)) | ((af & 0xFUL) << shift);
    }
}

void SysTick_Handler(void) {
    g_ms_ticks++;
}

void TIM2_IRQHandler(void) {
    uint32_t sr = TIM2->SR;
    if ((sr & (1UL << 1)) != 0U) {
        uint32_t cap = TIM2->CCR1; /* Leitura limpa CC1IF */
        uint8_t next = (uint8_t)((g_ic_head + 1U) % IC_RING_SIZE);
        if (next != g_ic_tail) {
            g_ic_ring[g_ic_head] = cap;
            g_ic_head = next;
        }
    }
    if ((sr & (1UL << 2)) != 0U) {
        TIM2->SR = ~(1UL << 2);
    }
}

void TIM6_DAC_IRQHandler(void) {
    if ((TIM6->SR & 1UL) != 0U) {
        TIM6->SR = 0UL;
        g_ctrl_tick_pending = 1U;
    }
}

void USART1_IRQHandler(void) {
    uint32_t isr = USART1->ISR;
    if ((isr & (1UL << 3)) != 0U) {
        USART1->ICR = (1UL << 3); /* Limpa overrun error */
    }
    if ((isr & (1UL << 5)) != 0U) {
        uint8_t byte = (uint8_t)(USART1->RDR & 0xFFU);
        uint16_t next = (uint16_t)((g_rx_head + 1U) % RX_RING_SIZE);
        if (next != g_rx_tail) {
            g_rx_ring[g_rx_head] = byte;
            g_rx_head = next;
        }
    }
}

void bsp_stm32h723_init_hw(void) {
    /* Garante HSI ativo (64 MHz) e força SYSCLK = HSI (limpa PLL residual do DFU :leave) */
    RCC->CR |= 1UL;
    while ((RCC->CR & (1UL << 2)) == 0U) {
    }
    RCC->CFGR = 0UL;
    while ((RCC->CFGR & (7UL << 3)) != 0U) {
    }

    /* Habilita clocks de GPIOA, GPIOE, TIM2, TIM6, TIM15 e USART1 */
    RCC->AHB4ENR |= (1UL << 0) | (1UL << 4);
    (void)RCC->AHB4ENR;
    RCC->APB1LENR |= (1UL << 0) | (1UL << 4);
    (void)RCC->APB1LENR;
    RCC->APB2ENR |= (1UL << 4) | (1UL << 16);
    (void)RCC->APB2ENR;

    /* Saídas seguras imediatas antes de configurar timers */
    gpio_set_output(GPIOA, PIN_BRIDGE_EN_PA1, false);
    gpio_set_output(GPIOE, PIN_LED_PE3, false);

    /* TIM15_CH1 (PA2, AF4): PWM 1 kHz com duty 0 e MOE desabilitado no boot */
    uint32_t pwm_psc = 0U;
    uint32_t pwm_arr = 63999U;
    (void)stm32h723_calc_pwm_params(BOARD_TIM_CLK_HZ, BOARD_PWM_FREQ_HZ, &pwm_psc, &pwm_arr);
    TIM15->CR1 = 0UL;
    TIM15->BDTR = 0UL;
    TIM15->PSC = pwm_psc;
    TIM15->ARR = pwm_arr;
    TIM15->CCR1 = 0UL;
    TIM15->CCMR1 = (6UL << 4) | (1UL << 3); /* PWM modo 1 + preload */
    TIM15->CCER = (1UL << 0);
    TIM15->EGR = 1UL;
    TIM15->CR1 = (1UL << 7) | (1UL << 0);
    gpio_set_af(GPIOA, PIN_PWM_PA2, 4U, 0U);

    /* TIM2_CH1 (PA0, AF1): Input Capture 32 bits @ 1 MHz, sem pull interno */
    uint32_t ic_psc = 63U;
    (void)stm32h723_calc_counter_psc(BOARD_TIM_CLK_HZ, BOARD_IC_FREQ_HZ, &ic_psc);
    TIM2->CR1 = 0UL;
    TIM2->PSC = ic_psc;
    TIM2->ARR = 0xFFFFFFFFUL;
    TIM2->CCMR1 = (1UL << 0) | (3UL << 4); /* CC1S=TI1 + filtro digital */
    TIM2->CCER = (1UL << 0);               /* Borda de subida */
    TIM2->DIER = (1UL << 1);               /* CC1IE */
    TIM2->EGR = 1UL;
    TIM2->SR = 0UL;
    TIM2->CR1 = 1UL;
    gpio_set_af(GPIOA, PIN_ENCODER_PA0, 1U, 0U);
    nvic_enable_irq(TIM2_IRQn);

    /* TIM6: Tick determinístico @ 50 Hz (20 ms) */
    TIM6->CR1 = 0UL;
    TIM6->PSC = (BOARD_TIM_CLK_HZ / 1000UL) - 1UL; /* 1 kHz */
    TIM6->ARR = (1000UL / BOARD_CTRL_FREQ_HZ) - 1UL; /* 19 -> 20 ms */
    TIM6->DIER = 1UL;
    TIM6->EGR = 1UL;
    TIM6->SR = 0UL;
    TIM6->CR1 = 1UL;
    nvic_enable_irq(TIM6_DAC_IRQn);

    /* USART1 (PA9 TX / PA10 RX, AF7): 115200 8N1 para JSON Lines */
    gpio_set_af(GPIOA, PIN_USART1_TX_PA9, 7U, 0U);
    gpio_set_af(GPIOA, PIN_USART1_RX_PA10, 7U, 1U); /* Pull-up no RX */
    USART1->CR1 = 0UL;
    USART1->BRR = (BOARD_SYSCLK_HZ + (BOARD_USART_BAUD / 2UL)) / BOARD_USART_BAUD;
    USART1->CR1 = (1UL << 5) | (1UL << 3) | (1UL << 2) | (1UL << 0);
    nvic_enable_irq(USART1_IRQn);

    /* SysTick @ 1 kHz */
    SysTick->LOAD = (BOARD_SYSCLK_HZ / 1000UL) - 1UL;
    SysTick->VAL = 0UL;
    SysTick->CTRL = 7UL;

    /* USB CDC ACM em PA11/PA12 (USB1 OTG_HS FS interno) */
    usb_cdc_init();
}

void bsp_stm32h723_emergency_safe(void) {
    TIM15->CCR1 = 0UL;
    TIM15->BDTR &= ~(1UL << 15);
    GPIOA->BSRR = (1UL << (PIN_BRIDGE_EN_PA1 + 16U));
    g_hal_state.pwm_enabled = false;
    g_hal_state.bridge_enabled = false;
    g_hal_state.last_duty = 0.0f;
}

void bsp_stm32h723_led_toggle(void) {
    GPIOE->ODR ^= (1UL << PIN_LED_PE3);
}

uint32_t bsp_stm32h723_millis(void) {
    return g_ms_ticks;
}

bool bsp_stm32h723_consume_ctrl_tick(void) {
    if (g_ctrl_tick_pending != 0U) {
        g_ctrl_tick_pending = 0U;
        return true;
    }
    return false;
}

bool bsp_stm32h723_pop_ic_edge(uint32_t *out_ticks) {
    if (out_ticks == NULL || g_ic_tail == g_ic_head) {
        return false;
    }
    *out_ticks = g_ic_ring[g_ic_tail];
    g_ic_tail = (uint8_t)((g_ic_tail + 1U) % IC_RING_SIZE);
    return true;
}

static bool poll_next_rx_byte(uint8_t *out_byte) {
    if (g_rx_tail != g_rx_head) {
        *out_byte = g_rx_ring[g_rx_tail];
        g_rx_tail = (uint16_t)((g_rx_tail + 1U) % RX_RING_SIZE);
        return true;
    }
    return usb_cdc_read_byte(out_byte);
}

bool bsp_stm32h723_poll_rx_line(char *out_buf, size_t cap, size_t *out_len) {
    if (out_buf == NULL || out_len == NULL || cap == 0U) {
        return false;
    }

    uint8_t raw_byte = 0U;
    while (poll_next_rx_byte(&raw_byte)) {
        char ch = (char)raw_byte;

        if (ch == '\r') {
            continue;
        }
        if (ch == '\n') {
            size_t len = g_line_pos;
            g_line_pos = 0U;
            if (len == 0U) {
                continue;
            }
            if (len >= cap) {
                continue;
            }
            for (size_t i = 0; i < len; i++) {
                out_buf[i] = g_line_accum[i];
            }
            out_buf[len] = '\0';
            *out_len = len;
            return true;
        }
        if (g_line_pos < (sizeof(g_line_accum) - 1U)) {
            g_line_accum[g_line_pos++] = ch;
        } else {
            /* Linha excedeu limite; descarta até o próximo '\n' */
            g_line_pos = sizeof(g_line_accum) - 1U;
        }
    }
    return false;
}

static void target_set_pwm_duty(void *ctx, float duty_0_to_1) {
    (void)ctx;
    if (duty_0_to_1 < 0.0f) {
        duty_0_to_1 = 0.0f;
    }
    if (duty_0_to_1 > 1.0f) {
        duty_0_to_1 = 1.0f;
    }
    g_hal_state.last_duty = duty_0_to_1;
    g_hal_state.pwm_enabled = (duty_0_to_1 > 0.0f);

    uint32_t arr = TIM15->ARR;
    uint32_t ccr = (uint32_t)(duty_0_to_1 * (float)(arr + 1U));
    if (ccr > arr + 1U) {
        ccr = arr + 1U;
    }
    TIM15->CCR1 = ccr;
}

static void target_set_bridge_enable(void *ctx, bool enable) {
    (void)ctx;
    g_hal_state.bridge_enabled = enable;
    if (enable) {
        GPIOA->BSRR = (1UL << PIN_BRIDGE_EN_PA1);
        TIM15->BDTR |= (1UL << 15); /* MOE = 1 somente quando habilitado */
    } else {
        TIM15->BDTR &= ~(1UL << 15);
        GPIOA->BSRR = (1UL << (PIN_BRIDGE_EN_PA1 + 16U));
    }
}

static void target_force_safe_outputs(void *ctx) {
    (void)ctx;
    bsp_stm32h723_emergency_safe();
}

static uint64_t target_get_time_us(void *ctx) {
    (void)ctx;
    uint32_t ms1 = 0U;
    uint32_t ms2 = 0U;
    uint32_t val = 0U;
    do {
        ms1 = g_ms_ticks;
        val = SysTick->VAL;
        ms2 = g_ms_ticks;
    } while (ms1 != ms2);

    uint32_t ticks_per_ms = (BOARD_SYSCLK_HZ / 1000UL);
    uint32_t elapsed = (ticks_per_ms - 1UL) - (val % ticks_per_ms);
    uint32_t sub_us = elapsed / (BOARD_SYSCLK_HZ / 1000000UL);
    return ((uint64_t)ms1 * 1000ULL) + (uint64_t)sub_us;
}

static bool target_tx_line(void *ctx, const char *line, size_t len) {
    (void)ctx;
    if (line == NULL || len == 0U) {
        return false;
    }
    bool usb_ok = usb_cdc_write(line, len);
    bool uart_ok = true;
    for (size_t i = 0; i < len; i++) {
        uint32_t guard = 200000UL;
        while ((USART1->ISR & (1UL << 7)) == 0U) {
            if (--guard == 0U) {
                uart_ok = false;
                break;
            }
        }
        if (!uart_ok) {
            break;
        }
        USART1->TDR = (uint8_t)line[i];
    }
    return usb_ok || uart_ok;
}

static void target_watchdog_feed(void *ctx) {
    (void)ctx;
}

static bool target_pwm_is_enabled(void *ctx) {
    (void)ctx;
    return g_hal_state.pwm_enabled;
}

#else /* Compilação no host para testes unitários */

void bsp_stm32h723_init_hw(void) {}
void bsp_stm32h723_emergency_safe(void) {
    g_hal_state.pwm_enabled = false;
    g_hal_state.bridge_enabled = false;
    g_hal_state.last_duty = 0.0f;
}
void bsp_stm32h723_led_toggle(void) {}
uint32_t bsp_stm32h723_millis(void) { return 0U; }
bool bsp_stm32h723_consume_ctrl_tick(void) { return false; }
bool bsp_stm32h723_pop_ic_edge(uint32_t *out_ticks) { (void)out_ticks; return false; }
bool bsp_stm32h723_poll_rx_line(char *out_buf, size_t cap, size_t *out_len) {
    (void)out_buf;
    (void)cap;
    (void)out_len;
    return false;
}

static void target_set_pwm_duty(void *ctx, float duty_0_to_1) {
    (void)ctx;
    if (duty_0_to_1 < 0.0f) duty_0_to_1 = 0.0f;
    if (duty_0_to_1 > 1.0f) duty_0_to_1 = 1.0f;
    g_hal_state.last_duty = duty_0_to_1;
    g_hal_state.pwm_enabled = (duty_0_to_1 > 0.0f);
}
static void target_set_bridge_enable(void *ctx, bool enable) {
    (void)ctx;
    g_hal_state.bridge_enabled = enable;
}
static void target_force_safe_outputs(void *ctx) {
    (void)ctx;
    bsp_stm32h723_emergency_safe();
}
static uint64_t target_get_time_us(void *ctx) { (void)ctx; return 0ULL; }
static bool target_tx_line(void *ctx, const char *line, size_t len) {
    (void)ctx; (void)line; (void)len; return false;
}
static void target_watchdog_feed(void *ctx) { (void)ctx; }
static bool target_pwm_is_enabled(void *ctx) { (void)ctx; return g_hal_state.pwm_enabled; }

#endif /* TARGET_STM32H723 */

void bsp_stm32h723_bind_hal(BoardHal *hal) {
    if (hal == NULL) {
        return;
    }
    g_hal_state = (Stm32HalState){0};
    *hal = (BoardHal){
        .ctx = &g_hal_state,
        .set_pwm_duty = target_set_pwm_duty,
        .set_bridge_enable = target_set_bridge_enable,
        .force_safe_outputs = target_force_safe_outputs,
        .get_time_us = target_get_time_us,
        .tx_line = target_tx_line,
        .watchdog_feed = target_watchdog_feed,
        .pwm_is_enabled = target_pwm_is_enabled,
    };
    target_force_safe_outputs(&g_hal_state);
}

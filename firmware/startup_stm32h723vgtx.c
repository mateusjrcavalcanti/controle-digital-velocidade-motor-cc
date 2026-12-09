/*
 * Inicialização mínima do Cortex-M7 após DFU, com vetor de interrupções, FPU e tratamento de falhas que desabilita a ponte.
 */
#include "bsp_stm32h723.h"
#include "stm32h723_regs.h"

#include <stdint.h>

extern int main(void);

extern uint32_t _estack;
extern uint32_t _sidata;
extern uint32_t _sdata;
extern uint32_t _edata;
extern uint32_t _sbss;
extern uint32_t _ebss;

void Reset_Handler(void);
void Default_Handler(void);

void NMI_Handler(void) __attribute__((weak, alias("Default_Handler")));
void HardFault_Handler(void);
void MemManage_Handler(void) __attribute__((weak, alias("Default_Handler")));
void BusFault_Handler(void) __attribute__((weak, alias("Default_Handler")));
void UsageFault_Handler(void) __attribute__((weak, alias("Default_Handler")));
void SVC_Handler(void) __attribute__((weak, alias("Default_Handler")));
void DebugMon_Handler(void) __attribute__((weak, alias("Default_Handler")));
void PendSV_Handler(void) __attribute__((weak, alias("Default_Handler")));
void SysTick_Handler(void) __attribute__((weak, alias("Default_Handler")));
void TIM2_IRQHandler(void) __attribute__((weak, alias("Default_Handler")));
void TIM6_DAC_IRQHandler(void) __attribute__((weak, alias("Default_Handler")));
void OTG_HS_IRQHandler(void) __attribute__((weak, alias("Default_Handler")));

static void diag_led_init_on(void) {
    RCC->AHB4ENR |= (1UL << 4);
    (void)RCC->AHB4ENR;
    GPIOE->MODER = (GPIOE->MODER & ~(3UL << 6)) | (1UL << 6);
    GPIOE->BSRR = (1UL << (3U + 16U)); /* PE3 em nível baixo acende o LED azul */
}

static void diag_delay(volatile uint32_t count) {
    while (count--) {
    }
}

static void diag_fault_pattern(uint32_t pulses) {
    /* Garante SYSCLK = HSI 64 MHz para que os pulsos tenham duração legível */
    RCC->CR |= 1UL;
    while ((RCC->CR & (1UL << 2)) == 0U) {
    }
    RCC->CFGR = 0UL;

    diag_led_init_on();
    GPIOE->BSRR = (1UL << (3U + 16U)); /* Inicia apagado antes da pausa longa */
    while (1) {
        for (uint32_t p = 0; p < pulses; p++) {
            GPIOE->BSRR = (1UL << 3);          /* Pulso */
            diag_delay(12000000UL);
            GPIOE->BSRR = (1UL << (3U + 16U)); /* Intervalo */
            diag_delay(12000000UL);
        }
        diag_delay(48000000UL);
    }
}

void Default_Handler(void) {
    bsp_stm32h723_emergency_safe();
    diag_fault_pattern(3U); /* 3 piscadas = interrupção não tratada */
}

void HardFault_Handler(void) {
    bsp_stm32h723_emergency_safe();
    diag_fault_pattern(2U); /* 2 piscadas = HardFault */
}

void Reset_Handler(void) {
    diag_led_init_on();

    /* Sai do modo Run* do STM32H7 apenas se ACTVOSRDY ainda não estiver ativo */
    if ((PWR->CSR1 & (1UL << 13)) == 0U) {
        PWR->CR3 = (1UL << 1);
        while ((PWR->CSR1 & (1UL << 13)) == 0U) {
        }
    }

    /* Desabilita interrupções residuais do bootloader DFU antes de realocar VTOR */
    __asm volatile ("cpsid i");
    SysTick->CTRL = 0UL;
    for (uint32_t i = 0; i < 8U; i++) {
        NVIC_ICER[i] = 0xFFFFFFFFUL;
        NVIC_ICPR[i] = 0xFFFFFFFFUL;
    }

    /* Garante tabela de vetores na Flash (importante após salto via DFU :leave) */
    SCB_VTOR = 0x08000000UL;
    /* Habilita acesso completo à FPU (CP10 e CP11) antes de qualquer código float/double */
    SCB_CPACR |= (0xFUL << 20);
    __asm volatile ("dsb");
    __asm volatile ("isb");

    const volatile uint32_t *src = &_sidata;
    volatile uint32_t *dst = &_sdata;
    while (dst < &_edata) {
        *dst++ = *src++;
    }

    dst = &_sbss;
    while (dst < &_ebss) {
        *dst++ = 0U;
    }

    __asm volatile ("cpsie i");

    (void)main();

    bsp_stm32h723_emergency_safe();
    while (1) {
    }
}

typedef union {
    void (*fn)(void);
    const void *sp;
} VectorEntry;

__attribute__((section(".isr_vector")))
const VectorEntry g_pfnVectors[128] = {
    [0] = {.sp = &_estack},
    [1] = {.fn = Reset_Handler},
    [2] = {.fn = NMI_Handler},
    [3] = {.fn = HardFault_Handler},
    [4] = {.fn = MemManage_Handler},
    [5] = {.fn = BusFault_Handler},
    [6] = {.fn = UsageFault_Handler},
    [11] = {.fn = SVC_Handler},
    [12] = {.fn = DebugMon_Handler},
    [14] = {.fn = PendSV_Handler},
    [15] = {.fn = SysTick_Handler},
    [16 + TIM2_IRQn] = {.fn = TIM2_IRQHandler},
    [16 + TIM6_DAC_IRQn] = {.fn = TIM6_DAC_IRQHandler},
    [16 + OTG_HS_IRQn] = {.fn = OTG_HS_IRQHandler},
};

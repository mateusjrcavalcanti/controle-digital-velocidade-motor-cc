/*
 * Imagem mínima de diagnóstico para a WeAct STM32H723: pisca o LED PE3 em laço
 * ocupado, sem PWR, IRQ, FPU, .data ou .bss. Serve só para isolar problemas de
 * boot, pino e polaridade do LED.
 */
#include <stdint.h>

#define RCC_AHB4ENR  (*(volatile uint32_t *)0x580244E0UL)
#define GPIOE_MODER  (*(volatile uint32_t *)0x58021000UL)
#define GPIOE_BSRR   (*(volatile uint32_t *)0x58021018UL)

extern uint32_t _estack;

static void delay(volatile uint32_t n) {
    while (n--) {
    }
}

void Reset_Handler(void) {
    RCC_AHB4ENR |= (1UL << 4);
    (void)RCC_AHB4ENR;
    GPIOE_MODER = (GPIOE_MODER & ~(3UL << 6)) | (1UL << 6);

    for (;;) {
        GPIOE_BSRR = (1UL << 3);          /* PE3 alto */
        delay(3000000UL);
        GPIOE_BSRR = (1UL << (3 + 16));   /* PE3 baixo */
        delay(3000000UL);
    }
}

typedef union {
    void (*fn)(void);
    const void *sp;
} VectorEntry;

__attribute__((section(".isr_vector")))
const VectorEntry g_diag_vectors[2] = {
    {.sp = &_estack},
    {.fn = Reset_Handler},
};

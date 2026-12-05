#ifndef FIRMWARE_CORE_STM32H723_REGS_H
#define FIRMWARE_CORE_STM32H723_REGS_H

#include <stdint.h>

#define __IO volatile

typedef struct {
    __IO uint32_t CR1;
    __IO uint32_t CSR1;
    __IO uint32_t CR2;
    __IO uint32_t CR3;
    __IO uint32_t CPUCR;
    __IO uint32_t D3CR;
    __IO uint32_t WKUPCR;
    __IO uint32_t WKUPFR;
    __IO uint32_t WKUPEPR;
} PWR_TypeDef;

typedef struct {
    __IO uint32_t CR;
    __IO uint32_t HSICFGR;
    __IO uint32_t CRRCR;
    __IO uint32_t CSICFGR;
    __IO uint32_t CFGR;
    uint32_t RESERVED0;
    __IO uint32_t D1CFGR;
    __IO uint32_t D2CFGR;
    __IO uint32_t D3CFGR;
    uint32_t RESERVED1;
    __IO uint32_t PLLCKSELR;
    __IO uint32_t PLLCFGR;
    __IO uint32_t PLL1DIVR;
    __IO uint32_t PLL1FRACR;
    __IO uint32_t PLL2DIVR;
    __IO uint32_t PLL2FRACR;
    __IO uint32_t PLL3DIVR;
    __IO uint32_t PLL3FRACR;
    uint32_t RESERVED2;
    __IO uint32_t D1CCIPR;
    __IO uint32_t D2CCIP1R;
    __IO uint32_t D2CCIP2R;
    __IO uint32_t D3CCIPR;
    uint32_t RESERVED3;
    __IO uint32_t CIER;
    __IO uint32_t CIFR;
    __IO uint32_t CICR;
    uint32_t RESERVED4;
    __IO uint32_t BDCR;
    __IO uint32_t CSR;
    uint32_t RESERVED5;
    __IO uint32_t AHB3RSTR;
    __IO uint32_t AHB1RSTR;
    __IO uint32_t AHB2RSTR;
    __IO uint32_t AHB4RSTR;
    __IO uint32_t APB3RSTR;
    __IO uint32_t APB1LRSTR;
    __IO uint32_t APB1HRSTR;
    __IO uint32_t APB2RSTR;
    __IO uint32_t APB4RSTR;
    __IO uint32_t GCR;
    uint32_t RESERVED6;
    __IO uint32_t D3AMR;
    uint32_t RESERVED7[9];
    __IO uint32_t RSR;
    __IO uint32_t AHB3ENR;
    __IO uint32_t AHB1ENR;
    __IO uint32_t AHB2ENR;
    __IO uint32_t AHB4ENR;
    __IO uint32_t APB3ENR;
    __IO uint32_t APB1LENR;
    __IO uint32_t APB1HENR;
    __IO uint32_t APB2ENR;
    __IO uint32_t APB4ENR;
} RCC_TypeDef;

typedef struct {
    __IO uint32_t MODER;
    __IO uint32_t OTYPER;
    __IO uint32_t OSPEEDR;
    __IO uint32_t PUPDR;
    __IO uint32_t IDR;
    __IO uint32_t ODR;
    __IO uint32_t BSRR;
    __IO uint32_t LCKR;
    __IO uint32_t AFRL;
    __IO uint32_t AFRH;
} GPIO_TypeDef;

typedef struct {
    __IO uint32_t CR1;
    __IO uint32_t CR2;
    __IO uint32_t SMCR;
    __IO uint32_t DIER;
    __IO uint32_t SR;
    __IO uint32_t EGR;
    __IO uint32_t CCMR1;
    __IO uint32_t CCMR2;
    __IO uint32_t CCER;
    __IO uint32_t CNT;
    __IO uint32_t PSC;
    __IO uint32_t ARR;
    __IO uint32_t RCR;
    __IO uint32_t CCR1;
    __IO uint32_t CCR2;
    __IO uint32_t CCR3;
    __IO uint32_t CCR4;
    __IO uint32_t BDTR;
} TIM_TypeDef;

typedef struct {
    __IO uint32_t CR1;
    __IO uint32_t CR2;
    __IO uint32_t CR3;
    __IO uint32_t BRR;
    __IO uint32_t GTPR;
    __IO uint32_t RTOR;
    __IO uint32_t RQR;
    __IO uint32_t ISR;
    __IO uint32_t ICR;
    __IO uint32_t RDR;
    __IO uint32_t TDR;
    __IO uint32_t PRESC;
} USART_TypeDef;

typedef struct {
    __IO uint32_t CTRL;
    __IO uint32_t LOAD;
    __IO uint32_t VAL;
    __IO uint32_t CALIB;
} SysTick_TypeDef;

#define RCC_BASE     0x58024400UL
#define PWR_BASE     0x58024800UL
#define GPIOA_BASE   0x58020000UL
#define GPIOE_BASE   0x58021000UL
#define TIM2_BASE    0x40000000UL
#define TIM6_BASE    0x40001000UL
#define TIM15_BASE   0x40014000UL
#define USART1_BASE  0x40011000UL
#define SYSTICK_BASE 0xE000E010UL
#define NVIC_ISER_BASE 0xE000E100UL
#define NVIC_ICER_BASE 0xE000E180UL
#define NVIC_ICPR_BASE 0xE000E280UL
#define SCB_VTOR     (*((__IO uint32_t *)0xE000ED08UL))
#define SCB_CPACR    (*((__IO uint32_t *)0xE000ED88UL))

#define RCC     ((RCC_TypeDef *)RCC_BASE)
#define PWR     ((PWR_TypeDef *)PWR_BASE)
#define GPIOA   ((GPIO_TypeDef *)GPIOA_BASE)
#define GPIOE   ((GPIO_TypeDef *)GPIOE_BASE)
#define TIM2    ((TIM_TypeDef *)TIM2_BASE)
#define TIM6    ((TIM_TypeDef *)TIM6_BASE)
#define TIM15   ((TIM_TypeDef *)TIM15_BASE)
#define USART1  ((USART_TypeDef *)USART1_BASE)
#define SysTick ((SysTick_TypeDef *)SYSTICK_BASE)
#define NVIC_ISER ((__IO uint32_t *)NVIC_ISER_BASE)
#define NVIC_ICER ((__IO uint32_t *)NVIC_ICER_BASE)
#define NVIC_ICPR ((__IO uint32_t *)NVIC_ICPR_BASE)

#define TIM2_IRQn     28U
#define USART1_IRQn   37U
#define TIM6_DAC_IRQn 54U
#define OTG_HS_IRQn   77U

#define USB1_OTG_HS_BASE 0x40040000UL

static inline void nvic_enable_irq(uint32_t irqn) {
    NVIC_ISER[irqn >> 5U] = (1UL << (irqn & 31U));
}

#endif /* FIRMWARE_CORE_STM32H723_REGS_H */

#ifndef STM32F10X_MIN_H
#define STM32F10X_MIN_H
#include <stdint.h>
#define REG32(a) (*(volatile uint32_t *)(a))
typedef struct { volatile uint32_t CR, CFGR, CIR, APB2RSTR, APB1RSTR, AHBENR, APB2ENR, APB1ENR, BDCR, CSR; } RCC_Type;
typedef struct { volatile uint32_t CRL, CRH, IDR, ODR, BSRR, BRR, LCKR; } GPIO_Type;
typedef struct { volatile uint32_t SR, CR1, CR2, SMPR1, SMPR2, JOFR1, JOFR2, JOFR3, JOFR4, HTR, LTR, SQR1, SQR2, SQR3, JSQR, JDR1, JDR2, JDR3, JDR4, DR; } ADC_Type;
typedef struct { volatile uint32_t CR1, CR2, OAR1, OAR2, DR, SR1, SR2, CCR, TRISE; } I2C_Type;
typedef struct { volatile uint32_t SR, DR, BRR, CR1, CR2, CR3, GTPR; } USART_Type;
#define RCC ((RCC_Type*)0x40021000)
#define GPIOA ((GPIO_Type*)0x40010800)
#define GPIOB ((GPIO_Type*)0x40010C00)
#define ADC1 ((ADC_Type*)0x40012400)
#define USART1 ((USART_Type*)0x40013800)\n#define I2C1 ((I2C_Type*)0x40005400)
void SystemInit(void);
uint32_t SysTick_Config(uint32_t ticks);
#endif

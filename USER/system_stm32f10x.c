#include "stm32f10x_min.h"
#define SYST_CSR REG32(0xE000E010)
#define SYST_RVR REG32(0xE000E014)
#define SYST_CVR REG32(0xE000E018)
void SystemInit(void) {
    /* Keep the internal 8MHz HSI clock: simple, stable startup without external crystal assumptions. */
}
uint32_t SysTick_Config(uint32_t ticks) {
    if(ticks==0 || ticks>0xFFFFFFu) return 1;
    SYST_RVR=ticks-1; SYST_CVR=0; SYST_CSR=7; return 0;
}

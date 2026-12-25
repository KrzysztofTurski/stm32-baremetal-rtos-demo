#include "stm32f4xx.h"

/* Startup wywołuje SystemInit przed inicjalizacją .data i .bss.
   Ustawiamy jawnie zegar używany przez I2C1, USART2, SysTick i TIM2. */
void SystemInit(void)
{
    RCC->CR |= RCC_CR_HSION;
    while ((RCC->CR & RCC_CR_HSIRDY) == 0U) {}
    RCC->CFGR &= ~RCC_CFGR_SW;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_HSI) {}
    RCC->CFGR &= ~(RCC_CFGR_HPRE | RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2);
    SCB->VTOR = FLASH_BASE;
    __DSB();
    __ISB();
}

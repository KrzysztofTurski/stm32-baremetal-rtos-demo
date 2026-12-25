#include "adxl_irq.h"
#include "stm32f4xx.h"

#define INT1_PIN 5U                   /* NUCLEO D4 (PB5). */
#define INT1_LINE (1U << INT1_PIN)

volatile uint32_t adxlIrqCount;        /* IRQ counter. */
osMailbox2x32_t adxlEventMbox;          /* INT1 event mailbox. */

bool adxl_int1_high(void)
{
    return (GPIOB->IDR & INT1_LINE) != 0U;
}

void adxl_irq_arm(void)
{
    uint32_t saved = __get_PRIMASK();
    __disable_irq();
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOBEN;
    (void)RCC->AHB1ENR;
    RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;
    (void)RCC->APB2ENR;

    EXTI->IMR &= ~INT1_LINE;
    GPIOB->MODER &= ~(3U << (2U * INT1_PIN));    /* PB5 input. */
    GPIOB->PUPDR = (GPIOB->PUPDR & ~(3U << (2U * INT1_PIN))) |
                   (2U << (2U * INT1_PIN));     /* Pull-down on INT1. */
    /* Route EXTI5 to PB5. */
    SYSCFG->EXTICR[1] = (SYSCFG->EXTICR[1] & ~SYSCFG_EXTICR2_EXTI5) |
                         SYSCFG_EXTICR2_EXTI5_PB;
    EXTI->FTSR &= ~INT1_LINE;
    EXTI->RTSR |= INT1_LINE;                    /* Rising-edge trigger. */
    EXTI->PR = INT1_LINE;                       /* Clear EXTI5 pending bit (W1C). */
    NVIC_ClearPendingIRQ(EXTI9_5_IRQn);
    NVIC_SetPriority(EXTI9_5_IRQn, 8U);
    EXTI->IMR |= INT1_LINE;
    NVIC_EnableIRQ(EXTI9_5_IRQn);

    /* Pend EXTI if INT1 was asserted before arming. */
    if (adxl_int1_high())
        EXTI->SWIER |= INT1_LINE;
    __DSB();
    __set_PRIMASK(saved);
}

void EXTI9_5_IRQHandler(void)
{
    if ((EXTI->PR & INT1_LINE) != 0U) {
        EXTI->PR = INT1_LINE;                   /* Clear EXTI5 pending bit. */
        ++adxlIrqCount;
        osMailboxPutFromISR(&adxlEventMbox, 1U, 0U);  /* Notify the ADXL task. */
    }
    __DSB();
}

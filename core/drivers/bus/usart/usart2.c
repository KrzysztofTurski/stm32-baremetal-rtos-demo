#include "usart2.h"
#include "stm32f4xx.h"

#define GPIOAEN     (1U << 0)
#define USART2_EN   (1U << 17)

static void usart2_set_brr_overs16(uint32_t pclk_hz, uint32_t baud)
{

    uint32_t brr = (pclk_hz + (baud / 2U)) / baud;
    USART2->BRR = brr;
}

void usart2_init_16mhz_115200(void)
{
    /* Enable GPIOA clock. */
    RCC->AHB1ENR |= GPIOAEN;

    /* PA2 alternate function. */
    GPIOA->MODER &= ~(3U << (2U * 2U));   /* Clear MODER2. */
    GPIOA->MODER |=  (2U << (2U * 2U));   /* Select alternate function. */

    /* PA2 AF7 (USART2_TX). */
    GPIOA->AFR[0] &= ~(0xFU << (4U * 2U)); /* Clear AFRL2. */
    GPIOA->AFR[0] |=  (7U   << (4U * 2U)); /* Select AF7. */



    /* Enable USART2 clock. */
    RCC->APB1ENR |= USART2_EN;

    /* Disable USART2. */
    USART2->CR1 = 0;

    /* Set baud rate (PCLK1 = 16 MHz). */
    usart2_set_brr_overs16(16000000U, 115200U);

    /* Enable transmitter and USART2. */
    USART2->CR1 |= (1U << 3);   /* TE. */
    USART2->CR1 |= (1U << 13);  /* UE. */
}

void usart2_putc(char c)
{
    while (!(USART2->SR & USART_SR_TXE)) { }
    USART2->DR = (uint8_t)c;
}

void usart2_write(const char *s)
{
    while (*s) {
        if (*s == '\n') { usart2_putc('\r'); }
        usart2_putc(*s++);
    }
}

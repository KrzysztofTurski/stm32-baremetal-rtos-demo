#include "i2c1.h"

/* I2C1: PB8 (SCL), PB9 (SDA), AF4; PCLK1 = 16 MHz. */

#define GPIOBEN               (1U<<1)
#define I2C1EN                (1U<<21)

#define I2C_100KHZ            80U
#define SD_MODE_MAX_RISE_TIME 17U
#define I2C_TIMEOUT           100000U
#define BUS_ERRORS (I2C_SR1_AF | I2C_SR1_BERR | I2C_SR1_ARLO | I2C_SR1_OVR | I2C_SR1_TIMEOUT)

static void reset_controller(void)
{
    RCC->APB1RSTR |= RCC_APB1RSTR_I2C1RST;
    RCC->APB1RSTR &= ~RCC_APB1RSTR_I2C1RST;
    I2C1->CR2 = 16U;                 /* PCLK1 = 16 MHz. */
    I2C1->CCR = I2C_100KHZ;                 /* 100 kHz standard mode. */
    I2C1->TRISE = SD_MODE_MAX_RISE_TIME;
    I2C1->CR1 = I2C_CR1_PE | I2C_CR1_ACK;
}

void I2C1_init(void)
{
    RCC->AHB1ENR |= GPIOBEN;
    (void)RCC->AHB1ENR;

    /* PB8/PB9 alternate function. */
    GPIOB->MODER &= ~(3U<<(8*2));
    GPIOB->MODER |=  (2U<<(8*2));
    GPIOB->MODER &= ~(3U<<(9*2));
    GPIOB->MODER |=  (2U<<(9*2));

    /* Open-drain outputs. */
    GPIOB->OTYPER |= (1U<<8) | (1U<<9);

    /* Pull-ups. */
    GPIOB->PUPDR &= ~(3U<<(8*2));
    GPIOB->PUPDR |=  (1U<<(8*2));
    GPIOB->PUPDR &= ~(3U<<(9*2));
    GPIOB->PUPDR |=  (1U<<(9*2));

    /* I2C1 alternate function. */
    GPIOB->AFR[1] &= ~((0xFU << ((8-8)*4)) | (0xFU << ((9-8)*4)));
    GPIOB->AFR[1] |=  ((4U   << ((8-8)*4)) | (4U   << ((9-8)*4)));

    RCC->APB1ENR |= I2C1EN;
    (void)RCC->APB1ENR;

    reset_controller();
}

static bool wait_sr1(uint32_t bit)
{
    for (uint32_t i = 0; i < I2C_TIMEOUT; ++i) {
        uint32_t status = I2C1->SR1;
        if (status & BUS_ERRORS) return false;
        if (status & bit) return true;
    }
    return false;
}

static bool wait_idle(void)
{
    for (uint32_t i = 0; i < I2C_TIMEOUT; ++i) {
        if (!(I2C1->CR1 & I2C_CR1_STOP) && !(I2C1->SR2 & I2C_SR2_BUSY))
            return true;
    }
    return false;
}

static bool abort_transfer(void)
{
    /* Single-master recovery: finish transfer and reset I2C1. */
    if (I2C1->SR2 & I2C_SR2_MSL) {
        I2C1->CR1 |= I2C_CR1_STOP;
        (void)wait_idle();
    }
    reset_controller();
    return false;
}

static bool start_address(uint8_t addr_byte)
{
    I2C1->CR1 |= I2C_CR1_START;
    if (!wait_sr1(I2C_SR1_SB)) return false;
    I2C1->DR = addr_byte;
    return wait_sr1(I2C_SR1_ADDR);
}

static void clear_addr(void)
{
    (void)I2C1->SR1;
    (void)I2C1->SR2;
}

static bool select_register(uint8_t addr, uint8_t reg)
{
    if (!wait_idle()) return false;
    I2C1->CR1 = I2C_CR1_PE | I2C_CR1_ACK;       /* Reset POS before a new transfer. */
    if (!start_address((uint8_t)(addr << 1))) return false;
    clear_addr();
    I2C1->DR = reg;
    return wait_sr1(I2C_SR1_BTF);                /* Wait for register address transfer. */
}

bool I2C1_burstWrite(uint8_t addr, uint8_t reg, size_t n, const uint8_t *data)
{
    if (data == NULL || n == 0 || addr > 0x7FU) return false;
    if (!select_register(addr, reg)) return abort_transfer();
    while (n-- != 0U) {
        if (!wait_sr1(I2C_SR1_TXE)) return abort_transfer();
        I2C1->DR = *data++;
    }
    if (!wait_sr1(I2C_SR1_BTF)) return abort_transfer();
    I2C1->CR1 |= I2C_CR1_STOP;
    if (!wait_idle()) return abort_transfer();
    return true;
}

bool I2C1_burstRead(uint8_t addr, uint8_t reg, size_t n, uint8_t *data)
{
    if (data == NULL || n == 0 || addr > 0x7FU) return false;
    if (!select_register(addr, reg)) return abort_transfer();
    if (n == 2U) I2C1->CR1 |= I2C_CR1_POS;
    if (!start_address((uint8_t)((addr << 1) | 1U))) return abort_transfer();

    /* STM32F4 receive sequences differ for 1, 2 and >=3 bytes.
       Protect timing-critical steps from IRQs; the caller owns the bus mutex. */
    uint32_t saved = __get_PRIMASK();
    __disable_irq();
    if (n == 1U) I2C1->CR1 &= ~I2C_CR1_ACK;
    clear_addr();
    if (n == 1U) I2C1->CR1 |= I2C_CR1_STOP;
    if (n == 2U) I2C1->CR1 &= ~I2C_CR1_ACK;
    __set_PRIMASK(saved);

    if (n == 1U) {
        if (!wait_sr1(I2C_SR1_RXNE)) return abort_transfer();
        *data = (uint8_t)I2C1->DR;
    } else {
        while (n > 3U) {
            if (!wait_sr1(I2C_SR1_RXNE)) return abort_transfer();
            *data++ = (uint8_t)I2C1->DR;
            --n;
        }
        if (n == 3U) {
            if (!wait_sr1(I2C_SR1_BTF)) return abort_transfer();
            I2C1->CR1 &= ~I2C_CR1_ACK;          /* NACK the final byte. */
            *data++ = (uint8_t)I2C1->DR;
        }
        if (!wait_sr1(I2C_SR1_BTF)) return abort_transfer();
        saved = __get_PRIMASK();
        __disable_irq();
        I2C1->CR1 |= I2C_CR1_STOP;
        *data++ = (uint8_t)I2C1->DR;
        *data = (uint8_t)I2C1->DR;
        __set_PRIMASK(saved);
    }
    if (!wait_idle()) return abort_transfer();
    return true;
}

bool I2C1_byteWrite(uint8_t addr, uint8_t reg, uint8_t value)
{
    return I2C1_burstWrite(addr, reg, 1, &value);
}

bool I2C1_byteRead(uint8_t addr, uint8_t reg, uint8_t *data)
{
    return I2C1_burstRead(addr, reg, 1, data);
}

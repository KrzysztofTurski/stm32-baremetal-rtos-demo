
#ifndef I2C1_H_
#define I2C1_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "stm32f4xx.h"

void I2C1_init(void);
/* 7-bit address; false on transfer failure.
   After RTOS launch, the caller must hold the I2C1 mutex. */
bool I2C1_byteRead(uint8_t addr, uint8_t reg, uint8_t *data);
bool I2C1_byteWrite(uint8_t addr, uint8_t reg, uint8_t data);
bool I2C1_burstRead(uint8_t addr, uint8_t reg, size_t n, uint8_t *data);
bool I2C1_burstWrite(uint8_t addr, uint8_t reg, size_t n, const uint8_t *data);
/* SR1 bits. */
#define SR1_SB      (1U<<0)
#define SR1_ADDR    (1U<<1)
#define SR1_BTF     (1U<<2)
#define SR1_RXNE    (1U<<6)
#define SR1_TXE     (1U<<7)

/* SR2 bits. */
#define SR2_BUSY    (1U<<1)

/* CR1 bits. */
#define CR1_PE      (1U<<0)
#define CR1_START   (1U<<8)
#define CR1_STOP    (1U<<9)
#define CR1_ACK     (1U<<10)

#endif 

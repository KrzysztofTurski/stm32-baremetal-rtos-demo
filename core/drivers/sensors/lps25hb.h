#ifndef LPS25HB_H
#define LPS25HB_H

#include <stdint.h>
#include <stdbool.h>
#include "stm32f4xx.h"

/* LPS25HB pressure and temperature sensor. */

#define LPS25HB_WHOAMI_EXPECTED  0xBD

/* Initialize sensor. */
bool LPS25HB_init(void);

/* Read raw pressure. */
uint32_t LPS25HB_readPressure(void);

/* Read raw temperature. */
int16_t LPS25HB_readTemperature(void);

/* Read pressure and temperature in one transfer. */
bool LPS25HB_readSample(int16_t *temperature, uint32_t *pressure);

/* Read WHO_AM_I. */
uint8_t LPS25HB_readWhoAmI(void);

#endif /* LPS25HB_H */





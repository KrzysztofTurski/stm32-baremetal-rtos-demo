#include "lps25hb.h"
#include "i2c1.h"
#define LPS25HB_ADDR 0x5C
/* I2C1: PB8 (SCL), PB9 (SDA). */


bool LPS25HB_init(void)
{
    /* CTRL_REG1 = 0x20. */
    /* PD = 1, ODR = 12.5 Hz, BDU = 1. */

    return I2C1_byteWrite(LPS25HB_ADDR, 0x20, 0xB4);
}



static uint32_t pressure24(const uint8_t *data)
{
    return ((uint32_t)data[2] << 16) | ((uint32_t)data[1] << 8) | data[0];
}

static int16_t temperature16(const uint8_t *data)
{
    return (int16_t)(((uint16_t)data[1] << 8) | data[0]);
}

uint32_t LPS25HB_readPressure(void)
{
    uint8_t data[3];
    if (!I2C1_burstRead(LPS25HB_ADDR, 0x28 | 0x80, sizeof data, data)) return 0;
    return pressure24(data);
}

int16_t LPS25HB_readTemperature(void)
{
    uint8_t data[2];
    if (!I2C1_burstRead(LPS25HB_ADDR, 0x2B | 0x80, sizeof data, data)) return 0;
    return temperature16(data);
}

uint8_t LPS25HB_readWhoAmI(void)
{
    uint8_t who;
    if (!I2C1_byteRead(LPS25HB_ADDR, 0x0F, &who)) return 0;
    return who;
}

bool LPS25HB_readSample(int16_t *temperature, uint32_t *pressure)
{
    uint8_t raw[5];
    /* Set bit 7 for auto-increment from 0x28 to 0x2C. */
    if (!I2C1_burstRead(LPS25HB_ADDR, 0x28 | 0x80, sizeof raw, raw)) return false;
    *pressure = pressure24(raw);
    *temperature = temperature16(raw + 3);
    return true;
}

#include "adxl345.h"
#include "i2c1.h"

enum {
    DEVID         = 0x00,
    OFSX          = 0x1E,
    THRESH_ACT    = 0x24,
    ACT_INACT_CTL = 0x27,
    BW_RATE       = 0x2C,
    POWER_CTL     = 0x2D,
    INT_ENABLE    = 0x2E,
    INT_MAP       = 0x2F,
    INT_SOURCE    = 0x30,
    DATA_FORMAT   = 0x31,
    DATAX0        = 0x32,
    FIFO_CTL      = 0x38
};

static bool adxl_write(uint8_t reg, uint8_t value)
{
    return I2C1_byteWrite(ADXL345_ADDR, reg, value);
}

adxl_init_result_t adxl_init(uint8_t *devid)
{
    uint8_t old_source;
    static const uint8_t offsets[3] = {0, 0, 0};  /* Zero axis offsets. */
    /* Read DEVID. */
    if (!I2C1_byteRead(ADXL345_ADDR, DEVID, devid))
        return ADXL_ID_READ_ERROR;
    if (*devid != ADXL345_DEVID_VALUE)
        return ADXL_WRONG_ID;

    /* Reconfigure with sensor interrupts disabled after MCU reset. */
    if (!adxl_write(INT_ENABLE, 0x00) ||
        !adxl_write(POWER_CTL, 0x00) ||         /* Standby during configuration. */
        !adxl_write(DATA_FORMAT, 0x09) ||       /* Full resolution, +/-4 g, active-high IRQ. */
        !I2C1_burstWrite(ADXL345_ADDR, OFSX, sizeof offsets, offsets) ||
        !adxl_write(BW_RATE, 0x0A) ||           /* 100 Hz output data rate. */
        !adxl_write(FIFO_CTL, 0x00) ||          /* FIFO bypass. */
        !adxl_write(THRESH_ACT, ADXL345_THRESHOLD) ||
        !adxl_write(ACT_INACT_CTL, 0xF0) ||     /* AC-coupled activity on X, Y and Z. */
        !adxl_write(INT_MAP, 0x00) ||           /* Map activity to INT1. */
        !adxl_write(POWER_CTL, 0x08) ||         /* Enable measurement. */
        !adxl_read_source(&old_source) ||       /* Clear pending activity. */
        !adxl_write(INT_ENABLE, ADXL345_ACTIVITY))
        return ADXL_CONFIG_ERROR;
    return ADXL_OK;
}

bool adxl_read_source(uint8_t *source)
{
    /* Reading INT_SOURCE clears the activity interrupt. */
    return I2C1_byteRead(ADXL345_ADDR, INT_SOURCE, source);
}

static int16_t signed_axis(uint8_t lo, uint8_t hi)
{
    return (int16_t)(((uint16_t)hi << 8) | lo);
}

bool adxl_read_values(adxl_xyz_t *sample)
{
    uint8_t raw[6];
    /* Burst read XYZ from DATAX0 through DATAZ1. */
    if (!I2C1_burstRead(ADXL345_ADDR, DATAX0, sizeof raw, raw))
        return false;
    sample->x = signed_axis(raw[0], raw[1]);
    sample->y = signed_axis(raw[2], raw[3]);
    sample->z = signed_axis(raw[4], raw[5]);
    return true;
}

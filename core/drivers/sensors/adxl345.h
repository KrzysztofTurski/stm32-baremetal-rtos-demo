#ifndef ADXL345_H
#define ADXL345_H

#include <stdbool.h>
#include <stdint.h>

#define ADXL345_ADDR        0x53U   /* 7-bit address with SDO low. */
#define ADXL345_DEVID_VALUE 0xE5U
#define ADXL345_ACTIVITY    (1U << 4)
#define ADXL345_THRESHOLD   2U      /* Activity threshold: 2 x 62.5 mg = 125 mg. */

typedef struct {
    int16_t x;
    int16_t y;
    int16_t z;
} adxl_xyz_t;

typedef enum {
    ADXL_OK,
    ADXL_ID_READ_ERROR,
    ADXL_WRONG_ID,
    ADXL_CONFIG_ERROR
} adxl_init_result_t;

/* Caller owns I2C1. Reading INT_SOURCE clears activity. */
adxl_init_result_t adxl_init(uint8_t *devid);
bool adxl_read_source(uint8_t *source);
bool adxl_read_values(adxl_xyz_t *sample);

#endif

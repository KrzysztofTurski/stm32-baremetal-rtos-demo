#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>

#include "app.h"
#include "log.h"

#include "osKernel.h"
#include "osMailbox.h"
#include "osMutex.h"

#include "usart2.h"
#include "i2c1.h"
#include "lps25hb.h"
#include "hc_sr04.h"
#include "adxl345.h"
#include "adxl_irq.h"

#define QUANTA_MS 10U
/* Convert milliseconds to scheduler ticks, rounding up. */
#define MS_TO_TICKS(ms) (((ms) + QUANTA_MS - 1U) / QUANTA_MS)

static osMailbox2x32_t lpsMbox;
static osMailbox2x32_t sonarMbox;
static osMailbox2x32_t adxlDataMbox;   /* Latest XYZ sample. */
static osMutex_t i2c1Mutex;            /* Shared I2C1 bus mutex. */
static bool lpsReady;

/* ADXL diagnostic counters and status. */
volatile uint8_t adxlDeviceId;
volatile uint8_t adxlLastSource;
volatile adxl_init_result_t adxlBootStatus;
volatile uint32_t adxlMotionSamples;
volatile uint32_t adxlI2cErrors;

static inline uint32_t median3(uint32_t a, uint32_t b, uint32_t c)
{
    if (a > b) { uint32_t t = a; a = b; b = t; }
    if (b > c) { uint32_t t = b; b = c; c = t; }
    if (a > b) { uint32_t t = a; a = b; b = t; }
    return b;
}

/* Publish raw LPS samples. */
static void TaskLPS(void)
{
    while (1) {
        if (lpsReady) {
            int16_t temp_raw;
            uint32_t press_raw;
            osMutexLock(&i2c1Mutex);
            bool ok = LPS25HB_readSample(&temp_raw, &press_raw);
            osMutexUnlock(&i2c1Mutex);
            if (ok) osMailboxPut(&lpsMbox, (uint16_t)temp_raw, press_raw);
        }

        osThreadSleep(MS_TO_TICKS(6000U));
    }
}

/* Publish median-filtered sonar distance. */
static void TaskSonar(void)
{
    while (1) {
        uint32_t d1 = measure_distance_cm();
        osThreadSleep(MS_TO_TICKS(20U));

        uint32_t d2 = measure_distance_cm();
        osThreadSleep(MS_TO_TICKS(20U));

        uint32_t d3 = measure_distance_cm();

        uint32_t d_med = median3(d1, d2, d3);
        osMailboxPut(&sonarMbox, d_med, 0);

        osThreadSleep(MS_TO_TICKS(6000U));
    }
}

static bool service_motion(void)
{
    bool activity = false;
    adxl_xyz_t sample;
    /* Retry XYZ without rereading INT_SOURCE after activity is confirmed. */
    for (unsigned attempt = 0; attempt < 3; ++attempt) {
        bool ok = true;
        osMutexLock(&i2c1Mutex);
        if (!activity) {
            uint8_t source;
            ok = adxl_read_source(&source);
            if (ok) {
                adxlLastSource = source;
                activity = (source & ADXL345_ACTIVITY) != 0U;
            }
        }
        if (ok && activity) ok = adxl_read_values(&sample);
        osMutexUnlock(&i2c1Mutex);

        if (ok) {
            if (activity) {
                /* Pack X and Y in a; store Z in b. */
                uint32_t xy = (uint16_t)sample.x | ((uint32_t)(uint16_t)sample.y << 16);
                ++adxlMotionSamples;
                osMailboxPut(&adxlDataMbox, xy, (uint16_t)sample.z);
            }
            return true;
        }
        ++adxlI2cErrors;
        if (attempt < 2U) osThreadSleep(MS_TO_TICKS(25U));
    }
    return false;
}

static void TaskADXL(void)
{
    /* Arm INT1 after the scheduler starts. */
    if (adxlBootStatus == ADXL_OK) adxl_irq_arm();
    for (;;) {
        /* Wait for INT1; no payload needed. */
        osMailboxGet(&adxlEventMbox, NULL, NULL);
        while (!service_motion()) {
            /* Retry while INT1 stays high; no new rising edge is expected. */
            if (!adxl_int1_high()) break;
            osThreadSleep(MS_TO_TICKS(250U));            /* Delay before retry. */
            if (!adxl_int1_high()) break;
        }
    }
}

/* Single UART consumer. */
static void TaskLogger(void)
{
    uint32_t lastErrors = 0U;
    while (1) {
        uint32_t a, b;

        if (osMailboxTryGet(&adxlDataMbox, &a, &b)) {
            char buf[64];
            int16_t x = (int16_t)(uint16_t)a;
            int16_t y = (int16_t)(uint16_t)(a >> 16);
            int16_t z = (int16_t)(uint16_t)b;
            snprintf(buf, sizeof buf, "ADXL: motion X=%d Y=%d Z=%d\n", (int)x, (int)y, (int)z);
            log_write(buf);
        }
        uint32_t errors = adxlI2cErrors;
        if (errors != lastErrors) {
            char buf[48];
            snprintf(buf, sizeof buf, "ADXL: I2C errors=%lu\n", (unsigned long)errors);
            log_write(buf);
            lastErrors = errors;
        }
        if (osMailboxTryGet(&sonarMbox, &a, &b)) {
            char buf[48];
            if (a == 0xFFFFU) {
                snprintf(buf, sizeof(buf), "HC: Timeout/error\n");
            } else {
                snprintf(buf, sizeof(buf), "HC: D=%lu cm\n", (unsigned long)a);
            }
            log_write(buf);
        }

        if (osMailboxTryGet(&lpsMbox, &a, &b)) {
            int16_t  temp_raw  = (int16_t)(uint16_t)a;
            uint32_t press_raw = b;

            int32_t temp_scaled = 4250 + ((int32_t)temp_raw * 100) / 480;
            int t_int  = temp_scaled / 100;
            int t_frac = temp_scaled % 100;

            int32_t press_scaled = ((int32_t)press_raw * 100) / 4096;
            int p_int  = press_scaled / 100;
            int p_frac = press_scaled % 100;

            char buf[64];
            snprintf(buf, sizeof(buf),
                     "LPS : %d.%02d C | %d.%02d hPa\n",
                     t_int, t_frac, p_int, p_frac);
            log_write(buf);
        }

        osThreadSleep(MS_TO_TICKS(200U));
    }
}

void app_start(void)
{
    usart2_init_16mhz_115200();
    log_init();
    /* Startup logging runs before the scheduler. */
    usart2_write("USART2 OK\n");

    I2C1_init();
    lpsReady = LPS25HB_readWhoAmI() == LPS25HB_WHOAMI_EXPECTED && LPS25HB_init();

    HC_init();
    usart2_write("HC_SR04 OK\n");

    usart2_write(lpsReady ? "LPS25HB_OK\n" : "LPS25HB_ERROR\n");
    uint8_t id = 0;
    adxlBootStatus = adxl_init(&id);
    adxlDeviceId = id;
    switch (adxlBootStatus) {
    case ADXL_OK:
        usart2_write("ADXL345: DEVID OK (0xE5), ACTIVITY INT1\n");
        break;
    case ADXL_WRONG_ID: {
        char message[56];
        snprintf(message, sizeof message, "ADXL345: unexpected DEVID=0x%02X\n", (unsigned)id);
        usart2_write(message);
        break;
    }
    case ADXL_ID_READ_ERROR:
        usart2_write("ADXL345: DEVID read failed (I2C)\n");
        break;
    default:
        usart2_write("ADXL345: configuration failed (I2C)\n");
        break;
    }

    osMutexInit(&i2c1Mutex);

    osMailboxInit(&adxlEventMbox);
    osMailboxInit(&adxlDataMbox);
    osMailboxInit(&lpsMbox);
    osMailboxInit(&sonarMbox);


    osKernelInit();
    osKernelAddThreads(&TaskLPS, &TaskSonar, &TaskLogger, &TaskADXL);
    osKernelLaunch(QUANTA_MS);

    while (1) {}
}

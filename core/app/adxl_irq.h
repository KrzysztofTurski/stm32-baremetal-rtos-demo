#ifndef ADXL_IRQ_H
#define ADXL_IRQ_H

#include <stdbool.h>
#include <stdint.h>
#include "osMailbox.h"

void adxl_irq_arm(void);
bool adxl_int1_high(void);
extern volatile uint32_t adxlIrqCount;
/* INT1 event mailbox: ISR producer, TaskADXL consumer. */
extern osMailbox2x32_t adxlEventMbox;

#endif

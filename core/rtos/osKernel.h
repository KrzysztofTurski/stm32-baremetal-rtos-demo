#ifndef OSKERNEL_H_
#define OSKERNEL_H_

#include <stdint.h>

typedef enum {
    READY = 0,
    SLEEPING,
    BLOCKED_MUTEX,
	BLOCKED_MBOX_RX,


} threadState_t;

void    osKernelInit(void);
void    osKernelLaunch(uint32_t quanta_ms);

uint8_t osKernelAddThreads(void (*TaskLPS)(void),
                           void (*TaskSonar)(void),
                           void (*TaskLogger)(void),
                           void (*TaskADXL)(void));

void osThreadYield(void);
void osThreadSleep(uint32_t sleep_ms);

/* osThreadBlock: caller disables IRQs; function re-enables them.
 * osThreadUnblock: preserves IRQ state. */
void osThreadBlock(threadState_t reason);
void osThreadUnblock(int id);
int  osThreadGetId(void);

#endif

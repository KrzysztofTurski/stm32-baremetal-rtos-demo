#include "osKernel.h"
#include "stm32f4xx.h"

#define NUM_OF_THREADS    5    /* LPS, Sonar, Logger, ADXL, Idle. */
#define IDLE_THREAD_IDX   4

#define STACKSIZE         800
#define BUS_FREQ          16000000U

#define CTRL_ENABLE       (1U << 0)
#define CTRL_TICKINT      (1U << 1)
#define CTRL_CLKSRC       (1U << 2)

uint32_t MILLIS_PRESCALER;

typedef struct tcb {
    int32_t *stackPt;
    struct tcb *nextPt;
    volatile uint32_t sleepTime;
    threadState_t state;
} tcbType;

tcbType tcbs[NUM_OF_THREADS];
tcbType *currentPt;

/* Align thread stacks to 8 bytes. */
_Alignas(8) static int32_t TCB_STACK[NUM_OF_THREADS][STACKSIZE];

static void IdleTask(void);
void osSchedulerLaunch(void);
void osSchedulerRRWithSleep(void);

static void IdleTask(void)
{
    while (1) {
        __WFI();
    }
}

static void osKernelStackInit(int i)
{
    /* Initial context: 8 software-saved and 8 hardware-saved words. */
    tcbs[i].stackPt = &TCB_STACK[i][STACKSIZE - 16];

    TCB_STACK[i][STACKSIZE - 1]  = 0x01000000; /* xPSR (Thumb bit). */
    TCB_STACK[i][STACKSIZE - 3]  = 0x14141414;
    TCB_STACK[i][STACKSIZE - 4]  = 0x12121212;
    TCB_STACK[i][STACKSIZE - 5]  = 0x03030303;
    TCB_STACK[i][STACKSIZE - 6]  = 0x02020202;
    TCB_STACK[i][STACKSIZE - 7]  = 0x01010101;
    TCB_STACK[i][STACKSIZE - 8]  = 0x00000000;
    TCB_STACK[i][STACKSIZE - 9]  = 0x11111111;
    TCB_STACK[i][STACKSIZE - 10] = 0x10101010;
    TCB_STACK[i][STACKSIZE - 11] = 0x09090909;
    TCB_STACK[i][STACKSIZE - 12] = 0x08080808;
    TCB_STACK[i][STACKSIZE - 13] = 0x07070707;
    TCB_STACK[i][STACKSIZE - 14] = 0x06060606;
    TCB_STACK[i][STACKSIZE - 15] = 0x05050505;
    TCB_STACK[i][STACKSIZE - 16] = 0x04040404;
}

uint8_t osKernelAddThreads(void (*TaskLPS)(void),
                           void (*TaskSonar)(void),
                           void (*TaskLogger)(void),
                           void (*TaskADXL)(void))
{
    __disable_irq();

    tcbs[0].nextPt = &tcbs[1];
    tcbs[1].nextPt = &tcbs[2];
    tcbs[2].nextPt = &tcbs[3];
    tcbs[3].nextPt = &tcbs[IDLE_THREAD_IDX];
    tcbs[IDLE_THREAD_IDX].nextPt = &tcbs[0];

    osKernelStackInit(0);
    TCB_STACK[0][STACKSIZE - 2] = (int32_t)TaskLPS;

    osKernelStackInit(1);
    TCB_STACK[1][STACKSIZE - 2] = (int32_t)TaskSonar;

    osKernelStackInit(2);
    TCB_STACK[2][STACKSIZE - 2] = (int32_t)TaskLogger;

    osKernelStackInit(3);
    TCB_STACK[3][STACKSIZE - 2] = (int32_t)TaskADXL;

    osKernelStackInit(IDLE_THREAD_IDX);
    TCB_STACK[IDLE_THREAD_IDX][STACKSIZE - 2] = (int32_t)IdleTask;

    for (int i = 0; i < NUM_OF_THREADS; i++) {
        tcbs[i].sleepTime = 0;
        tcbs[i].state = READY;
    }

    currentPt = &tcbs[0];

    __enable_irq();
    return 1;
}

void osKernelInit(void)
{
    MILLIS_PRESCALER = (BUS_FREQ / 1000U);
}

void osKernelLaunch(uint32_t quanta_ms)
{
    SysTick->CTRL = 0;
    SysTick->VAL  = 0;
    SysTick->LOAD = (quanta_ms * MILLIS_PRESCALER) - 1U;

    NVIC_SetPriority(SysTick_IRQn, 14);
    NVIC_SetPriority(PendSV_IRQn, 15);

    SysTick->CTRL = CTRL_CLKSRC | CTRL_TICKINT | CTRL_ENABLE;

    osSchedulerLaunch();
}

void osThreadYield(void)
{
    SCB->ICSR |= SCB_ICSR_PENDSVSET_Msk;
}

void osThreadSleep(uint32_t sleep_ms)
{
    __disable_irq();
    currentPt->sleepTime = sleep_ms;
    currentPt->state = SLEEPING;
    osThreadYield();
    __enable_irq();

}

void SysTick_Handler(void)
{
    /* Update sleep counters and request a context switch each tick. */
    for (int i = 0; i < NUM_OF_THREADS; i++) {
        if (tcbs[i].sleepTime > 0) {
            tcbs[i].sleepTime--;
            if (tcbs[i].sleepTime == 0 && tcbs[i].state == SLEEPING) {
                tcbs[i].state = READY;
            }
        }
    }

    SCB->ICSR |= SCB_ICSR_PENDSVSET_Msk;
}

void osSchedulerRRWithSleep(void)
{
    for (int i = 0; i < NUM_OF_THREADS; i++) {
        currentPt = currentPt->nextPt;

        if (currentPt->state == BLOCKED_MUTEX)     continue;
        if (currentPt->state == BLOCKED_MBOX_RX)   continue;


        if (currentPt->state == SLEEPING)          continue;

        return;
    }

    currentPt = &tcbs[IDLE_THREAD_IDX];
}

int osThreadGetId(void)
{
    return (int)(currentPt - &tcbs[0]);
}

void osThreadBlock(threadState_t reason)
{
    /* Caller disables IRQs. Set state and pend PendSV before enabling IRQs. */
    currentPt->state = reason;

    SCB->ICSR |= SCB_ICSR_PENDSVSET_Msk;
    __DSB();
    __ISB();

    __enable_irq();
}

void osThreadUnblock(int id)
{
    tcbs[id].state = READY;
}

#include "osMailbox.h"
#include "osKernel.h"

static int findFirst(uint32_t mask)
{
    for (int i = 0; i < 32; i++) {
        if (mask & (1U << i)) return i;
    }
    return -1;
}

void osMailboxInit(osMailbox2x32_t *m)
{
    m->a = 0;
    m->b = 0;
    m->hasData = 0;
    m->waitingRxMask = 0;
}

/* IRQs must be disabled. Return 1 if a receiver was unblocked. */
static int putLocked(osMailbox2x32_t *m, uint32_t a, uint32_t b)
{
    /* Overwrite the sample and wake one waiting receiver. */
    m->a = a;
    m->b = b;
    m->hasData = 1;

    if (m->waitingRxMask != 0U) {
        int next = findFirst(m->waitingRxMask);
        m->waitingRxMask &= ~(1U << next);
        osThreadUnblock(next); /* Preserve IRQ state. */
        return 1;
    }
    return 0;
}

void osMailboxPut(osMailbox2x32_t *m, uint32_t a, uint32_t b)
{
    __disable_irq();
    (void)putLocked(m, a, b);
    __enable_irq();
}

void osMailboxPutFromISR(osMailbox2x32_t *m, uint32_t a, uint32_t b)
{
    uint32_t saved = __get_PRIMASK();
    __disable_irq();
    if (putLocked(m, a, b)) {
        /* Pend a context switch after the ISR. */
        SCB->ICSR = SCB_ICSR_PENDSVSET_Msk;
    }
    __set_PRIMASK(saved);
}

void osMailboxGet(osMailbox2x32_t *m, uint32_t *a, uint32_t *b)
{
    while (1) {
        __disable_irq();

        if (m->hasData) {
            uint32_t aa = m->a;
            uint32_t bb = m->b;
            m->hasData = 0;

            __enable_irq();

            if (a) *a = aa;
            if (b) *b = bb;
            return;
        }

        /* Register and block atomically to prevent a lost wakeup. */
        int me = osThreadGetId();
        m->waitingRxMask |= (1U << me);

        osThreadBlock(BLOCKED_MBOX_RX);
        /* Recheck the mailbox after wakeup. */
    }
}

int osMailboxTryGet(osMailbox2x32_t *m, uint32_t *a, uint32_t *b)
{
    __disable_irq();

    if (!m->hasData) {
        __enable_irq();
        return 0;
    }

    uint32_t aa = m->a;
    uint32_t bb = m->b;
    m->hasData = 0;

    __enable_irq();

    if (a) *a = aa;
    if (b) *b = bb;
    return 1;
}

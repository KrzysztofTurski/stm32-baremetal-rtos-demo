#ifndef USART2_H_
#define USART2_H_

#include <stdint.h>

/* Blocking USART2 TX. Serialize concurrent callers. */

void usart2_init_16mhz_115200(void);
void usart2_putc(char c);
void usart2_write(const char *s);

#endif

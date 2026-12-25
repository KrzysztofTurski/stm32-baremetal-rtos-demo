#ifndef LOG_H_
#define LOG_H_

/* Mutex-protected UART logging. */
void log_init(void);
void log_write(const char *s);

#endif

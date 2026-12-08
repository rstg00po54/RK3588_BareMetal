#ifndef OS_LOG_H
#define OS_LOG_H
#include <stdint.h>

void os_log_put(char c);
void os_log_msg(const char *s);
void os_log_val(const char *s, uint64_t v);
void os_log_number(uint64_t n);
void os_log_dec(const char *s, uint64_t n, const char *suffix);
void os_log_reset(void);
#endif

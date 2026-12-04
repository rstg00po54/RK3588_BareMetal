#ifndef ROCKUSB_LOG_H
#define ROCKUSB_LOG_H
#include <stdint.h>

void rockusb_log_put(char c);
void rockusb_log_msg(const char *s);
void rockusb_log_val(const char *s, uint64_t v);
void rockusb_log_number(uint64_t n);
void rockusb_log_dec(const char *s, uint64_t n, const char *suffix);
void rockusb_log_reset(void);
#endif

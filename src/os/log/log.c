#include "log.h"
#include "loader_platform.h"
#include "loader_log_stamp.h"
#include "shell/shell.h"

void os_log_put(char c) {
    shell_capture_rx();
    loader_uart_putc(c, 100000u, 0u);
    shell_capture_rx();
}
/* os_log_val() 分两次调用 msg，中间直接打印十六进制；每行只加一次前缀。 */
static unsigned log_line_start = 1;
void os_log_msg(const char *s) {
    while (*s) {
        if (*s == '\n') {
            os_log_put('\r');
            os_log_put('\n');
            ++s;
            log_line_start = 1;
            continue;
        }
        if (log_line_start && *s != '\r') {
            loader_log_stamp(os_log_put, loader_counter_ticks());
            const char *prefix = (s[0] == 'h' && s[1] == 'o' && s[2] == 't' && s[3] == ' ')
                                     ? "[hotload] "
                                     : "[loader] ";
            while (*prefix)
                os_log_put(*prefix++);
            log_line_start = 0;
        }
        os_log_put(*s++);
    }
}
void os_log_val(const char *s, uint64_t v) {
    os_log_msg(s);
    for (int i = 60; i >= 0; i -= 4)
        os_log_put("0123456789abcdef"[(v >> i) & 15]);
    os_log_msg("\n");
}
void os_log_number(uint64_t n) {
    char digits[20];
    unsigned i = 0;
    do {
        digits[i++] = '0' + n % 10u;
        n /= 10u;
    } while (n);
    while (i)
        os_log_put(digits[--i]);
}
void os_log_dec(const char *s, uint64_t n, const char *suffix) {
    os_log_msg(s);
    os_log_number(n);
    os_log_msg(suffix);
    os_log_msg("\n");
}
void os_log_reset(void) {
    log_line_start = 1;
}

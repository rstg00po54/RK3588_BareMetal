#include "shell.h"
#include "loader_platform.h"
#include "log/log.h"

#define UART LOADER_UART_BASE
#define put os_log_put
#define raw_text shell_raw_text

static unsigned shell_started, shell_len;
static char shell_line[80];

void shell_raw_text(const char *s) {
    while (*s)
        put(*s++);
}
void shell_prompt(void) {
    raw_text("cc@rk3588:~$ ");
}
int shell_poll(int busy, void (*dispatch)(const char *)) {
    if (busy)
        return 0;
    if (!shell_started) {
        shell_started = 1;
        raw_text("\r\nrk3588 resident shell; type help\r\n");
        shell_prompt();
    }
    if (!(*(volatile uint32_t *)(UART + 0x14) & 1u))
        return 0;
    unsigned char ch = (unsigned char)*(volatile uint32_t *)UART;
    if (ch == 3 || ch == 12) {
        shell_len = 0;
        shell_line[0] = 0;
        raw_text(ch == 12 ? "\033[2J\033[H" : "^C\r\n");
        shell_prompt();
    } else if (ch == 8 || ch == 127) {
        if (shell_len) {
            --shell_len;
            raw_text("\b \b");
        }
    } else if (ch == '\r' || ch == '\n') {
        static unsigned last_cr;
        if (ch == '\n' && last_cr) {
            last_cr = 0;
            return 0;
        }
        last_cr = ch == '\r';
        raw_text("\r\n");
        shell_line[shell_len] = 0;
        dispatch(shell_line);
        shell_len = 0;
        shell_line[0] = 0;
        return 1; /* Prompt follows kernel dispatch in os_main. */
    } else if (ch >= 32 && ch <= 126 && shell_len < sizeof(shell_line) - 1) {
        shell_line[shell_len++] = (char)ch;
        shell_line[shell_len] = 0;
        put((char)ch);
    }
    return 0;
}

#include "shell.h"
#include "loader_platform.h"
#include "log/log.h"

#define UART LOADER_UART_BASE
#define put os_log_put
#define raw_text shell_raw_text
#define RX_SIZE 1024u
#define RX_MASK (RX_SIZE - 1u)
/* 10 ms quiet time before dispatch: collect typical terminal paste bursts
 * before a synchronous command can block the primary CPU. */
#define RX_QUIET_TICKS 240000u

static unsigned shell_started, shell_len, last_cr, escape_state;
static char shell_line[80];
static unsigned rx_head, rx_tail, rx_fault;
static unsigned char rx_queue[RX_SIZE];
static uint64_t last_rx;

/* Primary CPU only; never dispatch or log from this routine. Also invoked
 * during UART TX so large diagnostic output does not starve RX. */
void shell_capture_rx(void)
{
    if (!shell_started)
        return;
    for (unsigned n = 0; n < 256; ++n) {
        uint32_t lsr = loader_mmio_read32(UART + 0x14u);
        if (lsr & 0x1eu) {
            rx_fault = 1;
            last_rx = loader_counter_ticks();
        }
        if (!(lsr & 1u))
            break;
        unsigned char ch = (unsigned char)loader_mmio_read32(UART);
        last_rx = loader_counter_ticks();
        if (rx_fault)
            continue;
        unsigned next = (rx_head + 1u) & RX_MASK;
        if (next == rx_tail) {
            rx_fault = 1;
            continue;
        }
        rx_queue[rx_head] = ch;
        rx_head = next;
    }
}

void shell_raw_text(const char *s)
{
    while (*s)
        put(*s++);
}

void shell_prompt(void)
{
    raw_text("cc@rk3588:~$ ");
}

static void reset_line(void)
{
    shell_len = 0;
    shell_line[0] = 0;
    escape_state = 0;
}

int shell_poll(int busy, void (*dispatch)(const char *))
{
    if (!shell_started) {
        if (busy)
            return 0;
        shell_started = 1;
        raw_text("\r\nrk3588 resident shell; type help\r\n");
        shell_prompt();
    }
    shell_capture_rx();
    if (busy)
        return 0;
    if (rx_fault) {
        /* Never execute a truncated line or the remaining tail of a paste. */
        rx_tail = rx_head;
        reset_line();
        last_cr = 0;
        if (loader_counter_ticks() - last_rx < RX_QUIET_TICKS)
            return 0;
        rx_fault = 0;
        raw_text("\r\nUART RX overflow/error; input discarded; retry\r\n");
        return 1;
    }
    for (unsigned n = 0; n < 128 && rx_tail != rx_head && !rx_fault; ++n) {
        unsigned char ch = rx_queue[rx_tail];
        /* Retain a line terminator until the paste burst is buffered.
         * New bytes can still be captured on later main-loop iterations. */
        if ((ch == '\r' || ch == '\n') &&
            loader_counter_ticks() - last_rx < RX_QUIET_TICKS)
            return 0;
        rx_tail = (rx_tail + 1u) & RX_MASK;
        if (ch == 3 || ch == 12) {
            reset_line();
            last_cr = 0;
            if (ch == 3)
                rx_tail = rx_head;
            raw_text(ch == 12 ? "\033[2J\033[H" : "^C\r\n");
            shell_prompt();
            continue;
        }
        if (ch == '\r' || ch == '\n') {
            escape_state = 0;
            if (ch == '\n' && last_cr) {
                last_cr = 0;
                continue;
            }
            last_cr = ch == '\r';
            if (rx_fault)
                break;
            raw_text("\r\n");
            if (rx_fault)
                break;
            shell_line[shell_len] = 0;
            dispatch(shell_line);
            reset_line();
            return 1; /* Kernel lifecycle dispatch still precedes next line. */
        }
        last_cr = 0;
        /* Consume ANSI CSI/SS3 (arrows, bracketed paste delimiters, etc.).
         * The minimal shell intentionally does not provide history. */
        if (ch == 27) {
            escape_state = 1;
            continue;
        }
        if (escape_state == 1) {
            escape_state = (ch == '[' || ch == 'O') ? 2 : 0;
            continue;
        }
        if (escape_state == 2) {
            if (ch >= 0x40 && ch <= 0x7e)
                escape_state = 0;
            continue;
        }
        if (ch == 8 || ch == 127) {
            if (shell_len) {
                shell_line[--shell_len] = 0;
                raw_text("\b \b");
            }
        } else if (ch >= 32 && ch <= 126) {
            if (shell_len >= sizeof(shell_line) - 1u) {
                rx_fault = 1;
                last_rx = loader_counter_ticks();
                break;
            }
            shell_line[shell_len++] = (char)ch;
            shell_line[shell_len] = 0;
            put((char)ch);
        }
    }
    return 0;
}

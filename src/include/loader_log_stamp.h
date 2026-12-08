#ifndef LOADER_LOG_STAMP_H
#define LOADER_LOG_STAMP_H
#include <stdint.h>

/* One shared timebase across SRAM and DDR: the physical 24 MHz counter.
 * Format elapsed counter time, not wall-clock time; no libc or heap.
 * Call only on the first non-newline character of a log line. */
static inline void loader_log_stamp(void (*put)(char), uint64_t ticks) {
    uint64_t ms = ticks / 24000u;
    uint64_t sec = ms / 1000u;
    unsigned frac = (unsigned)(ms % 1000u);
    char digits[20];
    unsigned n = 0;
    do {
        digits[n++] = (char)('0' + sec % 10u);
        sec /= 10u;
    } while (sec);
    put('[');
    while (n)
        put(digits[--n]);
    put('.');
    put((char)('0' + frac / 100u));
    put((char)('0' + (frac / 10u) % 10u));
    put((char)('0' + frac % 10u));
    put(']');
    put(' ');
}
#endif

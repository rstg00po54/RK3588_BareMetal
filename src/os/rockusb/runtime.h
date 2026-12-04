#ifndef ROCKUSB_RUNTIME_H
#define ROCKUSB_RUNTIME_H
#include "loader_platform.h"

static inline void barrier(void) {
    loader_dsb();
}
static inline uint64_t ticks(void) {
    return loader_counter_ticks();
}
static inline void delay(unsigned ms) {
    uint64_t t = ticks();
    for (unsigned i = 0; i < 20000000u; ++i)
        if (ticks() - t >= (uint64_t)ms * 24000)
            break;
}
static inline int app_cpu_ok(void) {
    uint64_t el, sctlr;
    __asm__ volatile("mrs %0, CurrentEL; mrs %1, sctlr_el3" : "=r"(el), "=r"(sctlr));
    return el == 12 && !(sctlr & 5u);
}
#endif

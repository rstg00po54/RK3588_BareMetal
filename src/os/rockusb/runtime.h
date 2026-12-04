#ifndef ROCKUSB_RUNTIME_H
#define ROCKUSB_RUNTIME_H
#include "loader_platform.h"

static inline void barrier(void) {
    loader_dsb();
}
static uint64_t ticks(void) {
    return loader_counter_ticks();
}
static inline void delay(unsigned ms) {
    uint64_t t = ticks();
    for (unsigned i = 0; i < 20000000u; ++i)
        if (ticks() - t >= (uint64_t)ms * 24000)
            break;
}
#endif

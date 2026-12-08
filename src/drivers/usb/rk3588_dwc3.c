#include "rk3588_dwc3.h"
#include "loader_platform.h"

#define USB 0xfc000000UL
#define DCTL 0xc704u
#define DSTS 0xc70cu
#define CNT 0xc40cu
#define RUN (1u << 31)
#define RESET (1u << 30)
#define HALT (1u << 22)

uint32_t rk3588_dwc3_read(unsigned off) {
    return loader_mmio_read32(USB + off);
}
void rk3588_dwc3_write(unsigned off, uint32_t v) {
    loader_mmio_write32(USB + off, v);
    loader_dsb();
}
int rk3588_dwc3_wait(unsigned off, uint32_t mask, uint32_t want, unsigned ms, void (*error)(const char *, uint64_t)) {
    uint64_t t = loader_counter_ticks();
    for (unsigned i = 0; i < 20000000u; ++i) {
        if ((rk3588_dwc3_read(off) & mask) == want)
            return 1;
        if (loader_counter_ticks() - t >= (uint64_t)ms * 24000)
            break;
    }
    if (error) {
        error("timeout reg ", off);
        error("timeout val ", rk3588_dwc3_read(off));
    }
    return 0;
}
/* Shared GRF read helpers, used by snapshot and hardware module. */
uint32_t rk3588_dwc3_soc_read(uintptr_t a) {
    return *(volatile uint32_t *)a;
}
void rk3588_dwc3_soc_mask(uintptr_t a, uint32_t mask, uint32_t value) {
    *(volatile uint32_t *)a = (mask << 16) | (value & mask);
    loader_dsb();
}
int rk3588_dwc3_halt(void) {
    rk3588_dwc3_write(DCTL, rk3588_dwc3_read(DCTL) & ~(RUN | RESET | (1u << 19)));
    uint64_t t = loader_counter_ticks();
    for (unsigned i = 0; i < 20000000u; ++i) {
        if (rk3588_dwc3_read(DSTS) & HALT)
            return 1;
        unsigned n = rk3588_dwc3_read(CNT) & 0xfffcu;
        if (n && n <= 256)
            rk3588_dwc3_write(CNT, n);
        if (loader_counter_ticks() - t >= 12000000u)
            break;
    }
    return 0;
}
int rk3588_dwc3_reset(void (*error)(const char *, uint64_t)) {
    rk3588_dwc3_write(DCTL, RESET);
    return rk3588_dwc3_wait(DCTL, RESET, 0, 500, error) &&
           rk3588_dwc3_wait(DSTS, HALT, HALT, 500, error);
}


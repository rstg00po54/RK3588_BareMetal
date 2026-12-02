#ifndef DDR_PLL18_H
#define DDR_PLL18_H
#include <stdint.h>
typedef struct
{
    void *ctx;
    uint32_t (*read)(void *, uint64_t);
    void (*write)(void *, uint64_t, uint32_t);
    void (*delay)(void *, uint32_t);
} pll_io;
/* Adapted 17bc interface: absolute MMIO addresses, reference clock Hz, target MHz, bank 0/1, raw header word. */
int pll_program(const pll_io *, uint64_t phycru, uint64_t cru, uint32_t ref_hz, uint32_t target,
                uint32_t bank, uint32_t header, uint32_t guard);
#endif

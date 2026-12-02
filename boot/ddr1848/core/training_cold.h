#ifndef TRAINING_COLD_H
#define TRAINING_COLD_H
#include <stdint.h>
/* Abstract per-channel IO, offsets from controller B or PHY. No physical backend. */
struct cold_io
{
    void *ctx;
    uint32_t (*read)(void *, unsigned, uint32_t);
    void (*write)(void *, unsigned, uint32_t, uint32_t);
    void (*delay)(void *, uint32_t);
};
enum
{
    COLD_CTL = 0,
    COLD_PHY = 1
};
/* 528MHz, type7/8, synchronous flag ff, mode=bank=0, scan rank selector 0.
 * -1 empty window, -2 invalid argument, -3 polling timeout, -4 chosen gap
 * if recheck enabled. Any failure after writes requires cold restart. */
int cold_mr12_scan(const struct cold_io *, unsigned polls, unsigned recheck, uint32_t *chosen);
/* Same outer guard, inner mode8 from V10. At 528MHz raw rank selector
 * 1 skips inner training; 3 normalizes to 0. PHY+b8[31:30] must be zero.
 * Not a complete dispatcher. No hardware validation. */
int cold_mode8(const struct cold_io *, unsigned rank, unsigned polls);
#endif

#ifndef TRAINING_HIGH_DISPATCH_H
#define TRAINING_HIGH_DISPATCH_H
#include "training_cold.h"
/* LPDDR4/4X, freq>1065, synchronous ff, scan requested (w7=1),
 * global image+14a04=0. op=8,16,24. R and T frequency equal.
 * rank=0,1,3; mode=0..3; bank=0..3. No actual HW backend. */
int training_high_dispatch(const struct cold_io *io, unsigned freq, unsigned rank, unsigned mode,
                           unsigned bank, unsigned op, unsigned polls);
/* Original image+0x14a04 scalar, not interpreted as a physical unit. */
int training_high_dispatch_ex(const struct cold_io *io, unsigned freq, unsigned rank, unsigned mode,
                              unsigned bank, unsigned op, unsigned polls, unsigned scan_requested,
                              uint32_t stored);
struct training_async_state
{
    unsigned stage, changed;
};
int training_high_async(const struct cold_io *, unsigned freq, unsigned rank, unsigned mode,
                        unsigned bank, unsigned op, unsigned arg8, unsigned polls,
                        unsigned scan_requested, uint32_t stored, struct training_async_state *);
#endif

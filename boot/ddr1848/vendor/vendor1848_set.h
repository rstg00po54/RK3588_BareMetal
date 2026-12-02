#ifndef VENDOR1848_SET_H
#define VENDOR1848_SET_H
#if __has_include("internal.h")
#include "internal.h"
#else
#include "dfs_native.h"
#endif
/* Original 93a4, fixed four-channel LP4/LP4X. rank 0/1 or 3 (both).
 * Reuse V36 native 2290/16c0; returns quantized voltage via actual.
 * On helper failure do not continue the scan; no rollback. */
int vendor1848_set_voltage(dfs_native *s, unsigned type, unsigned ch, unsigned rank, unsigned dram,
                           uint32_t value, uint32_t *actual);
#endif

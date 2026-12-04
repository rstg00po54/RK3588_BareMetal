#ifndef VENDOR1848_PREFIX_H
#define VENDOR1848_PREFIX_H
#if __has_include("internal.h")
#include "internal.h"
#else
#include "sram_boot.h"
#endif
/* Narrow LPDDR4X, four equal single-rank channels, original default 528->1848.
 * Callback-only prefix through aad0. No map, no DRAM access or handoff.
 * Requires fresh cold state, caller owns DSU and complete physical safety policy. */
typedef struct {
    unsigned stage, ch;
    int rc;
    main_cold_result cold;
} vendor1848_result;
int vendor1848_prefix(dfs_native *, uint64_t workspace, unsigned size, vendor1848_result *);
#endif

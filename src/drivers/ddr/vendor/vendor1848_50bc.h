#ifndef VENDOR1848_50BC_H
#define VENDOR1848_50BC_H
#if __has_include("internal.h")
#include "internal.h"
#else
#include "dfs_native.h"
#endif
/* Original 50BC, narrow four identity channels, 1 GiB each, LP4X 1848.
 * Callback-only. The caller owns cold-state and MMIO access validation.
 * Failure after stage 0 requires cold restart. No final map publication. */
struct vendor1848_50bc_result {
    unsigned stage, ch;
    uint32_t helper, type_rank, mr8;
    int error;
};
int vendor1848_50bc(dfs_native *, uint64_t h, uint64_t r, struct vendor1848_50bc_result *);
#endif

#ifndef VENDOR1848_DELAY_H
#define VENDOR1848_DELAY_H
#if __has_include("internal.h")
#include "internal.h"
#else
#include "dfs_native.h"
#endif
/* Original b004..b164, narrow single-rank LP4X 1848, bank zero.
 * Caller must have completed VREF and entered original paused state.
 * No physical backend or resume. Error requires cold restart. */
struct vendor1848_delay_result {
    unsigned stage, candidates, zero_scores;
    uint32_t lanes[16];
};
int vendor1848_delay_scan(dfs_native *, uint64_t h, uint64_t r, unsigned ch,
                          struct vendor1848_delay_result *);
#endif

#ifndef VENDOR1848_GROUP_H
#define VENDOR1848_GROUP_H
#if __has_include("internal.h")
#include "internal.h"
#else
#include "training_cold.h"
#endif
/* v1.18 a2e4..a524 (and aca0..acb0): single-rank LP4X 1848 MHz.
 * Call only after ccb4 saved the channel state. Stops before acb4 rank
 * training, VREF, and cd78 restore. No MMIO backend is provided. */
struct vendor1848_group_result {
    unsigned stage, candidates;
    uint16_t score[2];
    uint8_t fine[2], coarse[2];
};
int vendor1848_group_scan(const struct cold_io *, unsigned polls, struct vendor1848_group_result *);
#endif

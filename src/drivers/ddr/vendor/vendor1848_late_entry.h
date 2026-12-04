#ifndef VENDOR1848_LATE_ENTRY_H
#define VENDOR1848_LATE_ENTRY_H
#if __has_include("internal.h")
#include "internal.h"
#else
#include "dfs_native.h"
#endif
#include "vendor1848_group.h"
/* Narrow cold LPDDR4X 1848 MHz, four identity-mapped channels, one rank,
 * bank zero. Original a2b8..a540 and acb4..ace0. Stops before VREF.
 * State remains saved/paused on success; any failure after stage 0
 * requires cold restart. No physical backend. */
struct vendor1848_late_entry_result {
    unsigned stage, ranks_trained;
    struct vendor1848_group_result group;
};
int vendor1848_late_entry(dfs_native *, uint64_t h, uint64_t r, unsigned ch,
                          struct vendor1848_late_entry_result *);
#endif

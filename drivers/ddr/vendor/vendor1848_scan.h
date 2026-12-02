#ifndef VENDOR1848_SCAN_H
#define VENDOR1848_SCAN_H
#if __has_include("internal.h")
#include "internal.h"
#else
#include "dfs_native.h"
#endif
#include "vendor1848_vref.h"
/* Narrow original DRAM VREF fragment adc0..afc8, LPDDR4X 1848,
 * single rank. Caller must already be in the original paused late state.
 * No PHY scan, final VREF application, controller resume or handoff.
 * Errors after MMIO begins require cold restart; no timeout rollback. */
struct vendor1848_scan_result {
    unsigned stage, count, measured, rejected;
    uint32_t original, low, high, restored;
    struct vendor1848_vref_result best;
    struct vendor1848_vref_row rows[VENDOR1848_VREF_MAX];
};
int vendor1848_dram_scan(dfs_native *, uint64_t h, uint64_t r, unsigned ch,
                         struct vendor1848_scan_result *);
/* Original a590..ad20, type8 single rank. Restore original voltage before
 * returning candidate. Reject empty window instead of applying voltage zero. */
struct vendor1848_phy_result {
    unsigned stage, attempted, retries, valid, stopped_early;
    uint32_t original, first, last, selected, restored;
};
int vendor1848_phy_scan(dfs_native *, uint64_t h, uint64_t r, unsigned ch,
                        struct vendor1848_phy_result *);
/* Original afcc..b004, ad54..b5cc. Apply selected PHY then DRAM voltage,
 * update bank-zero MR14 shadow and commit. No controller resume. */
int vendor1848_apply_vref(dfs_native *, uint64_t h, uint64_t r, unsigned ch,
                          const struct vendor1848_phy_result *,
                          const struct vendor1848_scan_result *);
#endif

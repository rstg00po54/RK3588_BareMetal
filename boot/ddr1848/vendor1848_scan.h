#ifndef VENDOR1848_SCAN_H
#define VENDOR1848_SCAN_H
#include "dfs_native.h"
#include "vendor1848_vref.h"
/* Narrow original DRAM VREF fragment adc0..afc8, LPDDR4X 1848,
 * single rank. Caller must already be in the original paused late state.
 * No PHY scan, final VREF application, controller resume or handoff.
 * Errors after MMIO begins require cold restart; no timeout rollback. */
struct vendor1848_scan_result {
 unsigned stage,count,measured,rejected;
 uint32_t original,low,high,restored;
 struct vendor1848_vref_result best;
 struct vendor1848_vref_row rows[VENDOR1848_VREF_MAX];
};
int vendor1848_dram_scan(dfs_native *,uint64_t h,uint64_t r,unsigned ch,struct vendor1848_scan_result *);
#endif

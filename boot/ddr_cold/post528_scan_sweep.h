#ifndef DDR_POST528_SCAN_SWEEP_H
#define DDR_POST528_SCAN_SWEEP_H
#include "cold_steps.h"
/* Offline fixed type8 / 528 MHz / one-rank reference only. The caller
 * must establish the original paused channel state, not live DDR. */
int post528_scan_first_score(const uint32_t a[8], const uint32_t b[8], unsigned fine,
                             unsigned coarse, uint32_t record[2]);
int post528_scan_sweep_first(const struct cold_io *, unsigned ch, uint32_t record[2]);
int post528_scan_sweep_second(const struct cold_io *, unsigned ch, uint32_t record[16]);
#endif

#ifndef DDR_POST528_SCAN_SCORE_H
#define DDR_POST528_SCAN_SCORE_H
#include <stdint.h>
/* Original b64c..b6ac: eight packed low/high samples per side.
 * Each record: fine[7:0], coarse[15:8], best score[31:16].
 * Pure calculation, no hardware access. */
int post528_scan_score(const uint32_t a[8], const uint32_t b[8], unsigned fine, unsigned coarse,
                       uint32_t record[16]);
#endif

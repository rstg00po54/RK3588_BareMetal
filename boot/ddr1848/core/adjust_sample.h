#ifndef ADJUST_SAMPLE_H
#define ADJUST_SAMPLE_H
#include <stdint.h>
/* A pure subset of 3af4: 3e10..3ea4 validity gate. Rank is zero-based.
 * Phase is the internal pass index (0 or 1), not the API mode. */
int adjust_sample_valid(uint32_t status, uint32_t a, uint32_t b, uint32_t rank, uint32_t phase);
#endif

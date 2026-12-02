#ifndef VENDOR1848_TEMPMAP_H
#define VENDOR1848_TEMPMAP_H
#include <stdint.h>
/* 1174: local word pair, not physical MMIO. c[0] is frequency, c[1] type,
 * c[2] R+1B8 descriptor word. Exact ARM 32-bit shift semantics.
 * Caller supplies non-aliasing input/output. */
int vendor1848_pack1174(const uint32_t g[27], const uint32_t c[3], unsigned ch, uint32_t pair[2]);
/* Narrow 50BC planning model: four identity channels, single-rank LP4X,
 * 1 GiB per channel. MR8 samples supplied by caller, no MR commands here.
 * Values are for temporary setup only; no register writes or map publication. */
struct vendor1848_tempmap_plan
{
    uint32_t type_rank, mr8, words[4][2], sched[4], size[4];
};
int vendor1848_tempmap_plan(const uint32_t g[4][27], const uint32_t c[3], const uint32_t mr8[4],
                            struct vendor1848_tempmap_plan *out);
#endif

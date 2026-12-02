#ifndef DDR_SECOND528_PLAN_H
#define DDR_SECOND528_PLAN_H
#include <stdint.h>
#include "lp4x_geometry.h"
struct second528_plan
{
    uint32_t map_index;
    uint32_t ctl_map[10]; /* B+30004, B+3000c..3002c */
    uint32_t sys_map[8];  /* FD586300..31c, mirror FD587240..25c */
    uint32_t ctl_mstr;
    uint32_t mr14;
    uint64_t capacity_candidate;
};
/* Pure planning only. Fixed observed four-channel MR8=12, single rank.
 * No MMIO; output unchanged on rejection. Not a second-pass driver. */
int second528_plan(const struct lp4x_geo geo[4], const uint8_t mr8[4], unsigned candidate_mask,
                   struct second528_plan *out);
#endif

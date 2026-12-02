#ifndef DDR_SWITCH18_H
#define DDR_SWITCH18_H
#include "pll.h"
/* 2944 wrapper, explicit addresses instead of vendor descriptor. No target backend. */
int dfi_pll_switch(const pll_io *, uint64_t ctl, uint64_t phycru, uint64_t cru, uint64_t grf,
                   uint32_t channel, uint32_t typ, uint32_t bank, uint32_t hz, uint32_t rate,
                   uint32_t header, uint32_t poll_limit, uint32_t guard);
#endif

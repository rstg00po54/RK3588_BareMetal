#ifndef DDR_POST528_OPERATING_MODE_H
#define DDR_POST528_OPERATING_MODE_H
#include "cold_steps.h"
/* RK3588 TRM Part2 DDRCTL_STAT[2:0] and PWRCTL[4,0,11].
 * After cb78 and scan_resume the original enables automatic power-down.
 * Only accept that mode with the corresponding policy, never init or SR. */
static inline int post528_operating_mode(const struct cold_io *i, uintptr_t b, uint32_t stat) {
    unsigned mode = stat & 7U;
    if (mode == 1)
        return 1;
    if (mode != 2)
        return 0;
    return (i->read(i->ctx, b + 0x10180) & 0x811U) == 0x10U;
}
#endif

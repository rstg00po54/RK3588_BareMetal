#ifndef CTL_INIT_H
#define CTL_INIT_H
#include "controller.h"
/* Offline trace. seed[] contains initial offset/value pairs; out[64] minimum.
 * type 7/8 only. mode is original fourth argument. No hardware I/O. */
int ctl_init_lp4(const uint32_t *p, uint32_t *t, uint32_t h0, uint32_t h4, uint32_t freq,
                 uint32_t ranks, uint32_t geom_c, uint32_t geom10, uint32_t mode, uint32_t header14,
                 const uint8_t *row, const struct ctl_write *seed, unsigned seeds,
                 struct ctl_write *out);
#endif

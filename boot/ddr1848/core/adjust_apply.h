#ifndef ADJUST_APPLY_H
#define ADJUST_APPLY_H
#include <stdint.h>
typedef struct
{
    uint32_t (*read)(void *, uint32_t);
    void (*write)(void *, uint32_t, uint32_t);
    void *ctx;
} adjust_io;
/* Offsets relative to PHY. rank_count 0..2; delta is packed signed magnitude. */
int adjust_apply(const adjust_io *io, unsigned rank_count, unsigned phase, const uint32_t delta[2]);
#endif

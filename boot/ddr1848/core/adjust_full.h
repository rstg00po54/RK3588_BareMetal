#ifndef ADJUST_FULL_H
#define ADJUST_FULL_H
#include "adjust_apply.h"
typedef struct
{
    adjust_io phy;
    unsigned (*enter)(void *);
    void (*leave)(void *, unsigned);
    void (*pulse)(void *);
    void (*delay)(void *, uint32_t);
} adjust_full_io;
/* Output arrays are optional and use halfword indices 2..2*n+1, matching vendor +4 byte prefix.
 * Original return 0 even for rejected samples. Optional reject_mask reports rejected pass/rank.
 * -2 invalid input, -3 finite poll timeout; after timeout do not reuse partial state. */
int adjust_3af4(const adjust_full_io *, unsigned type, unsigned freq, unsigned n, uint32_t t44,
                uint32_t t1ec, uint16_t *out0, uint16_t *out1, unsigned polls,
                uint32_t *reject_mask);
#endif

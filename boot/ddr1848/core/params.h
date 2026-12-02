#ifndef RK3588_PARAMS_H
#define RK3588_PARAMS_H
#include <stdint.h>
/* R[214], P[37], T[171], separate buffers, type 7/8 only. */
int params_lp4(uint32_t *r, uint32_t *p, uint32_t *t, unsigned freq, unsigned type,
               unsigned preserve);
#endif

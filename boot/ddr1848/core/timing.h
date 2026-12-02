#ifndef RK3588_DDR_TIMING_V3_H
#define RK3588_DDR_TIMING_V3_H
#include <stdint.h>
/* At least 37 P words, 171 T words; nonoverlapping, native little endian. */
int timing_lp4(const uint32_t *p, uint32_t *t, uint32_t type, uint32_t override);
void timing_set_override(uint32_t value);
/* Only LPDDR4/4X types 7/8 are reconstructed. */
int timing_dispatch(const uint32_t *p, uint32_t *t);
#endif

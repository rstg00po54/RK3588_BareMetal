#ifndef TRAINING_MATH_H
#define TRAINING_MATH_H
#include <stdint.h>
struct training_io {
    void *ctx;
    uint32_t (*read)(void *, uint32_t);
    void (*write)(void *, uint32_t, uint32_t);
};
/* Original window choice. Return -1 for empty window. Mask bit d represents delta d. */
int training_select(uint32_t base, uint32_t pass_mask);
/* Original ten-word transformation, with AArch64 UDIV-by-zero semantics. */
void training_pack_raw(const struct training_io *, const uint32_t raw[10], uint32_t period);
/* Optional validation for physical use; not part of vendor arithmetic. */
int training_validate(const uint32_t raw[10], uint32_t period);
uint32_t training_period(uint32_t b0, uint32_t b4);
#endif

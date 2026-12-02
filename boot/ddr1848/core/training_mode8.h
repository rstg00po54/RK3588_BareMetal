#ifndef TRAINING_MODE8_H
#define TRAINING_MODE8_H
#include "training_math.h"
/* Only the inner 528MHz path: caller must perform original outer guard and preparation.
 * rank_index is the raw selector in original w21, not a physical rank count.
 * 0/1 select individual rank bits; 3 selects both. No real hardware validation. */
int training_mode8_inner(const struct training_io *, void (*delay_us)(void *, uint32_t),
                         unsigned rank_index, unsigned polls);
int training_mode8_after_dispatch(const struct training_io *, void (*delay_us)(void *, uint32_t),
                                  unsigned rank_index, unsigned polls);
#endif

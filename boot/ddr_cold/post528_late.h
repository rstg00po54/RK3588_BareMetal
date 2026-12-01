#ifndef DDR_POST528_LATE_H
#define DDR_POST528_LATE_H
#include "train528_mode8.h"
struct post528_late_result { uint32_t groups[2], lanes[16]; struct cold_mode8_result mode8; unsigned stage, zero_scores, restored_taps; };
/* Fixed 528/type8/FSP0/rank0 offline reference. Failure is terminal;
 * do not resume normal traffic or reuse a partially changed channel. */
int post528_late_channel(const struct cold_io *,unsigned ch,unsigned polls,struct post528_late_result *);
/* Experimental all-zero score fallback. Mixed zero/nonzero fails closed. */
int post528_late_channel_retain(const struct cold_io *,unsigned ch,unsigned polls,struct post528_late_result *);
#endif

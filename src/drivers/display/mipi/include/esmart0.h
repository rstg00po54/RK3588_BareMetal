/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef ESMART0_H
#define ESMART0_H
#include "vop2_video_plan.h"
struct esmart0_fb {
    uint64_t dma;
    uint32_t width, height, stride_bytes;
    size_t allocation_bytes;
};
struct esmart0_plan {
    struct video_reg regs[24];
    size_t count, required_bytes;
};
/* VP2 exclusive display ownership, ARGB8888, 1:1 scaling.
 * Register plan only; leaves region0 disabled until explicit commit. */
int esmart0_make_plan(const struct display_mode *, const struct esmart0_fb *,
                      struct esmart0_plan *);
/* CPU buffer must map to the same DMA allocation; caller cleans cache. */
int esmart0_colorbars(const struct esmart0_fb *, uint32_t *cpu, size_t cpu_bytes);
#endif

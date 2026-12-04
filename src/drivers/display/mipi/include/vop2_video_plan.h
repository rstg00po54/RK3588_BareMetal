/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef VOP2_VIDEO_PLAN_H
#define VOP2_VIDEO_PLAN_H
#include <stdint.h>
#include <stddef.h>
struct display_mode {
    uint32_t width, height, hfp, hsync, hbp, vfp, vsync, vbp, pixel_hz;
};
struct video_reg {
    uint16_t offset;
    uint32_t mask, value;
};
struct vop2_video_plan {
    struct video_reg vop[12], dsi[12];
    size_t vop_count, dsi_count;
    uint32_t dclk_hz, ipi_hz, cfg_done;
};
/* VP2, one uncompressed RGB888 DSI link. Pure partial plan, not a complete
 * VOP initialization. Caller must configure overlay, AXI, plane format,
 * clocks, GRF, DMA/cache, polarity and panel before applying. */
int vop2_video_plan(unsigned port, const struct display_mode *, uint32_t lane_hz, unsigned lanes,
                    struct vop2_video_plan *);
#endif

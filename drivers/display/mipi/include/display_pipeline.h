/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef DISPLAY_PIPELINE_H
#define DISPLAY_PIPELINE_H
#include "dsi2_host.h"
#include "esmart0.h"
enum display_video_mode
{
    DISPLAY_SYNC_PULSE = 0,
    DISPLAY_SYNC_EVENT = 1,
    DISPLAY_BURST = 2
};
enum display_blank_flags
{
    DISPLAY_HSA_HS = 1u << 4,
    DISPLAY_HBP_HS = 1u << 5,
    DISPLAY_HFP_HS = 1u << 6
};
struct display_board
{
    void *ctx;
    struct dsi2_io host_io;
    int (*prepare)(void *, unsigned port, uint32_t dclk_hz, uint32_t sys_hz);
    int (*vop_read)(void *, uint16_t, uint32_t *);
    int (*vop_write)(void *, uint16_t, uint32_t);
    int (*grf_rgb888)(void *, unsigned port);
    int (*panel_power)(void *, int);
    int (*backlight)(void *, int);
    int (*cache_clean)(void *, void *, size_t);
    /* Must confirm all DMA stopped before returning success. */
    int (*quiesce)(void *);
};
struct display_config
{
    unsigned port;
    struct display_mode mode;
    struct dsi2_uboot_config link;
    struct esmart0_fb fb;
    uint32_t *cpu;
    size_t cpu_bytes;
    const uint8_t *panel_sequence;
    size_t sequence_bytes;
    unsigned video_mode, blank_flags;
    int noncontinuous;
};
struct display_pipeline
{
    const struct display_board *board;
    struct dsi2_host host;
    unsigned port, phase;
    int last_error, cleanup_error;
};
/* Zero-initialize pipeline before first use. No hardware until board prepare
 * verifies ownership, power, all clocks, MMU bypass, other windows disabled,
 * all VPs in standby, RGB888 polarity/format and framebuffer DMA mapping.
 * prepare and quiesce must tolerate partial failures. */
int display_pipeline_start(struct display_pipeline *, const struct display_board *,
                           const struct display_config *);
int display_pipeline_stop(struct display_pipeline *);
#endif

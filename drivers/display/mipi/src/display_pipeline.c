// SPDX-License-Identifier: GPL-2.0-only
/* RK3588 ordering and register fields based on Rockchip U-Boot,
 * (C) Copyright 2008-2017 Fuzhou Rockchip Electronics Co., Ltd.
 * See docs/stage10.md. */
#include "display_pipeline.h"
enum
{
    PREP = 1,
    HOST = 2,
    PANEL = 4,
    VOP = 8,
    LIGHT = 16,
    RUN = 32
};
#define CFG_DONE 0x00048004u
#define STANDBY (1u << 31)
static int vupdate(const struct display_board *b, uint16_t off, uint32_t mask, uint32_t val)
{
    uint32_t old = 0;
    if (mask != UINT32_MAX && b->vop_read(b->ctx, off, &old))
        return -2;
    return b->vop_write(b->ctx, off, (old & ~mask) | (val & mask)) ? -2 : 0;
}
static int vapply(const struct display_board *b, const struct video_reg *r, size_t n)
{
    for (size_t i = 0; i < n; i++)
        if (vupdate(b, r[i].offset, r[i].mask, r[i].value))
            return -2;
    return 0;
}
static int video_start(struct dsi2_host *h, const struct vop2_video_plan *p, unsigned mode,
                       unsigned blank)
{
    const struct dsi2_io *io = h->io;
    uint32_t v;
    if (!h->ready)
        return -1;
    if (io->read(io->ctx, 0x104, &v) ||
        io->write(io->ctx, 0x104, (v & ~1u) | (h->noncontinuous ? 1u : 0u)))
        return -2;
    for (size_t i = 0; i < p->dsi_count; i++)
    {
        const struct video_reg *r = &p->dsi[i];
        if (r->mask != UINT32_MAX || io->write(io->ctx, r->offset, r->value))
            return -2;
    }
    if (io->write(io->ctx, 0x20c, mode | blank) || io->write(io->ctx, 0x18, 3))
        return -2;
    for (unsigned i = 0; i <= 20000; i++)
    {
        if (io->read(io->ctx, 0x1c, &v))
            return -2;
        if (v == 3)
        {
            h->ready = 0;
            return 0;
        } /* no command API during video */
        if (i < 20000)
            io->delay_us(io->ctx, 1);
    }
    return -3;
}
int display_pipeline_stop(struct display_pipeline *p)
{
    if (!p || !p->board)
        return -1;
    const struct display_board *b = p->board;
    int bad = 0;
    if (p->phase & LIGHT)
        if (b->backlight(b->ctx, 0))
            bad = 1;
    if (p->phase & VOP)
    {
        if (vupdate(b, 0xe00, STANDBY, STANDBY))
            bad = 1;
        if (vupdate(b, 0x1810, 1, 0))
            bad = 1;
        if (vupdate(b, 0x028, 1u << (6 + p->port), 0))
            bad = 1;
        if (b->vop_write(b->ctx, 0, CFG_DONE))
            bad = 1;
    }
    if (p->phase & HOST)
        if (dsi2_host_stop(&p->host))
            bad = 1;
    if (p->phase & PANEL)
        if (b->panel_power(b->ctx, 0))
            bad = 1;
    if (p->phase & PREP)
        if (b->quiesce(b->ctx))
            bad = 1;
    p->cleanup_error = bad ? -4 : 0;
    /* Retain state on failure: caller must not release DMA allocation. */
    if (!bad)
        p->phase = 0;
    return p->cleanup_error;
}
int display_pipeline_start(struct display_pipeline *p, const struct display_board *b,
                           const struct display_config *c)
{
    struct vop2_video_plan vp;
    struct esmart0_plan ep;
    struct dsi2_uboot_plan dp;
    if (!p || p->phase || !b || !c || !b->prepare || !b->vop_read || !b->vop_write ||
        !b->grf_rgb888 || !b->panel_power || !b->backlight || !b->cache_clean || !b->quiesce ||
        !b->host_io.read || !b->host_io.write || !b->host_io.delay_us || !b->host_io.apb_reset ||
        !b->host_io.phy_power || c->video_mode > 2 || (c->blank_flags & ~0x70u) ||
        !c->panel_sequence || !c->sequence_bytes || c->mode.pixel_hz != c->link.pixel_hz ||
        dsi2_uboot_manual_plan(&c->link, &dp) ||
        vop2_video_plan(c->port, &c->mode, c->link.lane_hz, c->link.lanes, &vp) ||
        esmart0_make_plan(&c->mode, &c->fb, &ep) || !c->cpu || ((uintptr_t)c->cpu & 3) ||
        c->cpu_bytes < ep.required_bytes)
        return -1;
    *p = (struct display_pipeline){.board = b, .port = c->port, .phase = PREP};
    int rc = -2;
    if (b->prepare(b->ctx, c->port, vp.dclk_hz, c->link.sys_hz))
        goto fail;
    p->phase |= LIGHT;
    if (b->backlight(b->ctx, 0) || esmart0_colorbars(&c->fb, c->cpu, c->cpu_bytes) ||
        b->cache_clean(b->ctx, c->cpu, ep.required_bytes))
        goto fail;
    p->phase |= VOP;
    if (vupdate(b, 0xe00, STANDBY, STANDBY) || vupdate(b, 0x030, 1u << 28, 1u << 28) ||
        vapply(b, vp.vop, vp.vop_count) || vapply(b, ep.regs, ep.count))
        goto fail;
    /* The board must provide correct RGB/polarity/GRF and clock configuration. */
    if (b->grf_rgb888(b->ctx, c->port))
        goto fail;
    rc = dsi2_host_start(&p->host, &b->host_io, &c->link, c->noncontinuous);
    if (rc)
    {
        if (rc == -4)
            p->phase |= HOST;
        goto fail;
    }
    p->phase |= HOST;
    p->phase |= PANEL;
    rc = -2;
    if (b->panel_power(b->ctx, 1))
        goto fail;
    rc = dsi2_panel_sequence(&p->host, c->panel_sequence, c->sequence_bytes, 1);
    if (rc)
        goto fail;
    rc = -2;
    if (vupdate(b, 0x1810, 1, 1) || b->vop_write(b->ctx, 0, vp.cfg_done))
        goto fail;
    /* U-Boot display_enable enables CRTC before connector. */
    if (vupdate(b, 0xe00, STANDBY, 0))
        goto fail;
    rc = video_start(&p->host, &vp, c->video_mode, c->blank_flags);
    if (rc)
        goto fail;
    rc = -2;
    if (b->backlight(b->ctx, 1))
        goto fail;
    p->phase |= RUN;
    return 0;
fail:
    p->last_error = rc;
    return display_pipeline_stop(p) ? -4 : rc;
}

// SPDX-License-Identifier: GPL-2.0-only
/* Register calculations based on Rockchip U-Boot rockchip_vop2.c and
 * dw_mipi_dsi2.c, (C) 2008-2017 Fuzhou Rockchip Electronics Co., Ltd. */
#include "vop2_video_plan.h"
#define FULL UINT32_MAX
static void add(struct video_reg *r, size_t *n, uint16_t o, uint32_t m, uint32_t v)
{
    r[(*n)++] = (struct video_reg){o, m, v};
}
static uint64_t q16(uint32_t count, uint64_t hs, uint32_t pix)
{
    return (((uint64_t)count * hs << 16) + pix / 2) / pix;
}
int vop2_video_plan(unsigned port, const struct display_mode *m, uint32_t lane, unsigned lanes,
                    struct vop2_video_plan *out)
{
    if (!m || !out || port > 1 || lanes < 1 || lanes > 4 || !m->width || m->width > 4096 ||
        !m->height || m->height > 2304 || !m->hsync || !m->vsync || !m->pixel_hz ||
        m->pixel_hz % 4 || m->pixel_hz > 600000000u || lane < 80000000u || lane > 2500000000u)
        return -1;
    uint64_t ht = (uint64_t)m->width + m->hfp + m->hsync + m->hbp;
    uint64_t vt = (uint64_t)m->height + m->vfp + m->vsync + m->vbp;
    if (ht > 65535 || vt > 65535 || m->vfp > 1023 || m->vsync > 1023 || m->vbp > 1023 ||
        (uint64_t)m->pixel_hz * 24 > (uint64_t)lane * lanes)
        return -1;
    uint32_t hs = m->hsync + m->hbp, vs = m->vsync + m->vbp;
    uint64_t phy = ((uint64_t)lane + 8) / 16;
    uint64_t t[4] = {q16(m->hsync, phy, m->pixel_hz), q16(m->hbp, phy, m->pixel_hz),
                     q16(m->width, phy, m->pixel_hz), q16((uint32_t)ht, phy, m->pixel_hz)};
    for (unsigned i = 0; i < 4; i++)
        if (t[i] > 0x3fffffffu)
            return -1;
    struct vop2_video_plan p = {0};
    p.dclk_hz = m->pixel_hz;
    p.ipi_hz = m->pixel_hz / 4;
    p.cfg_done = 0x00048004;
    /* VP2 maps to mux zero on both links; mode bit cleared for single stream. */
    uint32_t mux = port ? (3u << 21) : (1u << 20);
    uint32_t en = 1u << (6 + port);
    add(p.vop, &p.vop_count, 0x028, mux | en, en);
    add(p.vop, &p.vop_count, 0x02c, (1u << (11 + port)) | (3u << (24 + 2 * port)), 0);
    add(p.vop, &p.vop_count, 0xe0c, 0xf, 0xa); /* core/out divide by 4 */
    add(p.vop, &p.vop_count, 0xe48, FULL, ((uint32_t)ht << 16) | m->hsync);
    add(p.vop, &p.vop_count, 0xe4c, FULL, (hs << 16) | (hs + m->width));
    add(p.vop, &p.vop_count, 0xe50, FULL, ((uint32_t)vt << 16) | m->vsync);
    add(p.vop, &p.vop_count, 0xe54, FULL, (vs << 16) | (vs + m->height));
    add(p.dsi, &p.dsi_count, 0x344, FULL, m->width);
    add(p.dsi, &p.dsi_count, 0x300, FULL, 0x50);
    for (unsigned i = 0; i < 4; i++)
        add(p.dsi, &p.dsi_count, (uint16_t)(0x304 + 8 * i), FULL, (uint32_t)t[i]);
    add(p.dsi, &p.dsi_count, 0x324, FULL, m->vsync);
    add(p.dsi, &p.dsi_count, 0x32c, FULL, m->vbp);
    add(p.dsi, &p.dsi_count, 0x334, FULL, m->height);
    add(p.dsi, &p.dsi_count, 0x33c, FULL, m->vfp);
    *out = p;
    return 0;
}

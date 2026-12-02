// SPDX-License-Identifier: GPL-2.0-only
/* Register calculations based on Rockchip U-Boot rockchip_vop2.c,
 * (C) Copyright 2008-2017 Fuzhou Rockchip Electronics Co., Ltd. */
#include "esmart0.h"
#define FULL UINT32_MAX
static int fb_size(const struct esmart0_fb *f, size_t *n)
{
    if (!f || !n || !f->width || f->width > 4096 || !f->height || f->height > 2304 || !f->dma ||
        f->dma > UINT32_MAX || (f->dma & 3) || f->stride_bytes % 4 ||
        f->stride_bytes < f->width * 4u || f->stride_bytes / 4u > 65535)
        return -1;
    uint64_t bytes = (uint64_t)f->stride_bytes * f->height;
    if (bytes > SIZE_MAX || bytes > f->allocation_bytes || bytes > 0x100000000ull - f->dma)
        return -1;
    *n = (size_t)bytes;
    return 0;
}
static void add(struct esmart0_plan *p, uint16_t o, uint32_t m, uint32_t v)
{
    p->regs[p->count++] = (struct video_reg){o, m, v};
}
int esmart0_make_plan(const struct display_mode *m, const struct esmart0_fb *f,
                      struct esmart0_plan *out)
{
    size_t bytes;
    if (!m || !out || fb_size(f, &bytes) || m->width != f->width || m->height != f->height ||
        (m->width & 1) || (m->height & 1) || !m->hsync || !m->vsync)
        return -1;
    uint64_t hs = (uint64_t)m->hsync + m->hbp, vs = (uint64_t)m->vsync + m->vbp;
    if (hs + m->width > 65535 || vs + m->height > 65535)
        return -1;
    struct esmart0_plan p = {0};
    p.required_bytes = bytes;
    /* Exclusive single layer: VP0/1 no layers, VP2 layer 0, VP3 last mixer. */
    add(&p, 0x600, (1u << 28) | (1u << 2), 1u << 28);
    add(&p, 0x604, 0xf, 2);
    add(&p, 0x608, 0x0300ffff, 0x02007088);
    add(&p, 0x6e8, 0xff000000, 38u << 24);
    add(&p, 0x6f8, 0xff, 23);
    add(&p, 0xe30, FULL, ((38u + (m->width + 1) / 2 - 1) << 16) | (m->hsync < 8 ? 8 : m->hsync));
    add(&p, 0xe34, FULL, ((uint32_t)hs << 16) | ((uint32_t)hs + m->width));
    add(&p, 0xe38, FULL, ((uint32_t)vs << 16) | ((uint32_t)vs + m->height));
    add(&p, 0xe40, 3, 0);
    add(&p, 0xe2c, FULL, 0);
    /* Disable region0 while configuring. Also disable other Esmart0 regions. */
    add(&p, 0x1810, 1, 0);
    add(&p, 0x1840, 1, 0);
    add(&p, 0x1870, 1, 0);
    add(&p, 0x18a0, 1, 0);
    add(&p, 0x1800, 1u << 1, 0);
    add(&p, 0x1804, 0x8001f1f0, 0x0000b0a0);
    add(&p, 0x1808, 2, 0);
    add(&p, 0x1830, 0x33, 0);
    add(&p, 0x1810, 0x0000533e, 0);
    add(&p, 0x181c, FULL, f->stride_bytes / 4);
    add(&p, 0x1814, FULL, (uint32_t)f->dma);
    uint32_t wh = ((m->height - 1) << 16) | (m->width - 1);
    add(&p, 0x1820, FULL, wh);
    add(&p, 0x1824, FULL, wh);
    add(&p, 0x1828, FULL, 0);
    *out = p;
    return 0;
}
int esmart0_colorbars(const struct esmart0_fb *f, uint32_t *cpu, size_t cpu_bytes)
{
    size_t bytes;
    static const uint32_t bars[] = {0xffffffff, 0xffffff00, 0xff00ffff, 0xff00ff00,
                                    0xffff00ff, 0xffff0000, 0xff0000ff, 0xff000000};
    if (!cpu || ((uintptr_t)cpu & 3) || fb_size(f, &bytes) || cpu_bytes < bytes)
        return -1;
    for (uint32_t y = 0; y < f->height; y++)
    {
        uint32_t *row = cpu + (size_t)y * (f->stride_bytes / 4u);
        for (uint32_t x = 0; x < f->width; x++)
            row[x] = bars[(uint64_t)x * 8 / f->width];
        for (uint32_t x = f->width; x < f->stride_bytes / 4u; x++)
            row[x] = 0xff000000;
    }
    return 0;
}

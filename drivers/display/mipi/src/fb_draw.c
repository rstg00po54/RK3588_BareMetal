/* SPDX-License-Identifier: GPL-2.0-only */
#include "fb_draw.h"
static int valid(const struct fb_surface *s)
{
    if (!s || !s->pixels || ((uintptr_t)s->pixels & 3u) || !s->width || !s->height ||
        (s->stride & 3u) || s->width > s->stride / 4u || s->height > s->bytes / s->stride)
        return 0;
    return (size_t)s->stride * s->height - 1u <= UINTPTR_MAX - (uintptr_t)s->pixels;
}
int fb_fill_rect(const struct fb_surface *s, uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                 uint32_t argb)
{
    if (!valid(s))
        return -1;
    if (x >= s->width || y >= s->height || !w || !h)
        return 0;
    if (w > s->width - x)
        w = s->width - x;
    if (h > s->height - y)
        h = s->height - y;
    for (uint32_t j = 0; j < h; ++j)
    {
        uint32_t *row = s->pixels + (size_t)(y + j) * (s->stride / 4u) + x;
        for (uint32_t i = 0; i < w; ++i)
            row[i] = argb;
    }
    return 0;
}
int fb_clear(const struct fb_surface *s, uint32_t argb)
{
    if (!valid(s))
        return -1;
    return fb_fill_rect(s, 0, 0, s->width, s->height, argb);
}
int fb_quadrants(const struct fb_surface *s)
{
    if (!valid(s))
        return -1;
    uint32_t x = s->width / 2u, y = s->height / 2u;
    if (fb_fill_rect(s, 0, 0, x, y, 0xffff0000u) ||
        fb_fill_rect(s, x, 0, s->width - x, y, 0xff00ff00u) ||
        fb_fill_rect(s, 0, y, x, s->height - y, 0xff0000ffu) ||
        fb_fill_rect(s, x, y, s->width - x, s->height - y, 0xffffffffu))
        return -1;
    return 0;
}

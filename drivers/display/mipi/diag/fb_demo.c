/* SPDX-License-Identifier: GPL-2.0-only */
#include "fb_draw.h"
/* Called only by the cold CODE472 test with its dedicated DDR stack.
 * The caller performs cache clean and display DMA setup. */
int code472_draw_demo(void)
{
    struct fb_surface s = {.pixels = (uint32_t *)(uintptr_t)0x10000000u,
                           .width = 1080,
                           .height = 1920,
                           .stride = 4320,
                           .bytes = 1080u * 1920u * 4u};
    if (fb_quadrants(&s))
        return -1;
    /* Center black rectangle with a smaller amber rectangle. */
    if (fb_fill_rect(&s, 360, 780, 360, 360, 0xff101010u) ||
        fb_fill_rect(&s, 390, 810, 300, 300, 0xffffb000u))
        return -1;
    return 0;
}

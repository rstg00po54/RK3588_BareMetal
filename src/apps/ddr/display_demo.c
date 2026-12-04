/* SPDX-License-Identifier: GPL-2.0-only */
/* 普通应用槽中的纯绘图演示：运行两次交替切换图案，退出时不关闭显示。 */
#include "ddr_app_abi.h"
#include "fb_draw.h"
uint32_t app_main(const struct ddr_app_api *api) {
    if (!api || api->abi != DDR_APP_ABI || api->size < sizeof(*api) || !api->puts ||
        !api->get_display || !api->flush_display)
        return 1;
    struct ddr_app_surface s;
    if (api->get_display(&s))
        return 1;
    struct fb_surface fb = {s.pixels, s.width, s.height, s.stride, s.bytes};
    if (!fb.pixels || fb.width != 1080 || fb.height != 1920 || fb.stride != 4320 ||
        fb.bytes != 4320u * 1920u)
        return 1;
    if (fb.pixels[0] == 0xffff0000u) {
        if (fb_clear(&fb, 0xff102040u) || fb_fill_rect(&fb, 160, 400, 760, 480, 0xff00c8b0u) ||
            fb_fill_rect(&fb, 300, 1080, 480, 480, 0xffffb000u))
            return 1;
    } else if (fb_quadrants(&fb) || fb_fill_rect(&fb, 360, 780, 360, 360, 0xff101010u) ||
               fb_fill_rect(&fb, 390, 810, 300, 300, 0xffffb000u))
        return 1;
    if (api->flush_display())
        return 1;
    api->puts("[graphics] frame updated; display remains active\n");
    return 0;
}

/* SPDX-License-Identifier: GPL-2.0-only */
/* 显示演示：仅绘图与会话生命周期，不访问显示控制器寄存器。 */
#include "ddr_app_abi.h"
#include "display_session.h"

static int draw_demo(const struct fb_surface *fb) {
    return fb_quadrants(fb) || fb_fill_rect(fb, 360, 780, 360, 360, 0xff101010) ||
           fb_fill_rect(fb, 390, 810, 300, 300, 0xffffb000);
}
static int verify_demo(const struct fb_surface *fb) {
    const volatile uint32_t *pixels = fb->pixels;
    return pixels[0] != 0xffff0000u || pixels[fb->bytes / 4u - 1u] != 0xffffffffu;
}
uint32_t app_main(const struct ddr_app_api *api) {
    if (!api || api->abi != DDR_APP_ABI || api->size < sizeof(*api) || !api->puts)
        return 1;
    struct display_session display = {0};
    struct fb_surface fb;
    api->puts("[mipi-c] cold EBF410125 test v2 (driver + demo)\n");
    int rc = display_init(&display, api->puts) || display_get_surface(&display, &fb) ||
             draw_demo(&fb) || display_flush(&display) || verify_demo(&fb) ||
             display_enable(&display) || display_monitor(&display, 120);
    if (!rc)
        api->puts("[mipi-c] framebuffer(): pass; observe panel\n");
    int stop = display.started ? display_shutdown(&display) : 0;
    return (rc || stop) ? 1 : 0;
}

#ifndef RK3588_FB_DRAW_H
#define RK3588_FB_DRAW_H
#include <stddef.h>
#include <stdint.h>
/* ARGB8888 surface, stride in bytes, caller-owned storage. */
struct fb_surface {
    uint32_t *pixels;
    uint32_t width, height, stride;
    size_t bytes;
};
int fb_fill_rect(const struct fb_surface *s, uint32_t x, uint32_t y,
                 uint32_t w, uint32_t h, uint32_t argb);
int fb_clear(const struct fb_surface *s, uint32_t argb);
int fb_quadrants(const struct fb_surface *s);
#endif

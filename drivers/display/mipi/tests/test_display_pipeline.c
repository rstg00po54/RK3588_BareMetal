#include <assert.h>
#include "display_pipeline.h"
struct fake
{
    uint32_t vop[0x2000 / 4], dsi[0x500 / 4];
    unsigned prepared, cleaned, grf, phy, panel, light, stopped, mode_fail, cleanup_fail;
};
static int vr(void *p, uint16_t o, uint32_t *v)
{
    struct fake *f = p;
    *v = f->vop[o / 4];
    return 0;
}
static int vw(void *p, uint16_t o, uint32_t v)
{
    struct fake *f = p;
    f->vop[o / 4] = v;
    return 0;
}
static int dr(void *p, uint16_t o, uint32_t *v)
{
    struct fake *f = p;
    *v = f->dsi[o / 4];
    return 0;
}
static int dw(void *p, uint16_t o, uint32_t v)
{
    struct fake *f = p;
    f->dsi[o / 4] = v;
    if (o == 0x18 && !(v == 3 && f->mode_fail))
        f->dsi[0x1c / 4] = v;
    return 0;
}
static void delay(void *p, unsigned us)
{
    (void)p;
    (void)us;
}
static int apb(void *p, int a)
{
    (void)p;
    (void)a;
    return 0;
}
static int phy(void *p, int a)
{
    ((struct fake *)p)->phy = (unsigned)a;
    return 0;
}
static int prepare(void *p, unsigned port, uint32_t dclk, uint32_t sys)
{
    struct fake *f = p;
    assert(port == 0 && dclk == 32000000 && sys == 80000000);
    f->prepared = 1;
    return 0;
}
static int grf(void *p, unsigned port)
{
    assert(port == 0);
    ((struct fake *)p)->grf = 1;
    return 0;
}
static int panel(void *p, int a)
{
    struct fake *f = p;
    if (a)
        assert(f->phy);
    f->panel = (unsigned)a;
    return 0;
}
static int light(void *p, int a)
{
    struct fake *f = p;
    if (a)
        assert(f->panel && f->dsi[0x1c / 4] == 3);
    f->light = (unsigned)a;
    return 0;
}
static int clean(void *p, void *buf, size_t bytes)
{
    struct fake *f = p;
    assert(f->prepared && bytes == 128 && ((uint32_t *)buf)[0] == 0xffffffff);
    f->cleaned = 1;
    return 0;
}
static int quiesce(void *p)
{
    struct fake *f = p;
    f->stopped = 1;
    return f->cleanup_fail ? -1 : 0;
}
int main(void)
{
    struct fake f = {0};
    struct display_board b = {.ctx = &f,
                              .host_io = {&f, dr, dw, delay, apb, phy},
                              .prepare = prepare,
                              .vop_read = vr,
                              .vop_write = vw,
                              .grf_rgb888 = grf,
                              .panel_power = panel,
                              .backlight = light,
                              .cache_clean = clean,
                              .quiesce = quiesce};
    uint32_t fb[32];
    const uint8_t seq[] = {5, 120, 1, 0x11, 5, 20, 1, 0x29};
    struct display_config c = {
        .port = 0,
        .mode = {16, 2, 8, 8, 8, 2, 2, 2, 32000000},
        .link = {4, 0, 80000000, 32000000, 960000000, 60000, 65000, 100000, 80000, 100000, 1},
        .fb = {0x10000000, 16, 2, 64, sizeof fb},
        .cpu = fb,
        .cpu_bytes = sizeof fb,
        .panel_sequence = seq,
        .sequence_bytes = sizeof seq,
        .video_mode = DISPLAY_BURST};
    struct display_pipeline p = {0};
    assert(display_pipeline_start(&p, &b, &c) == 0);
    assert(f.cleaned && f.grf && f.light && f.phy && f.panel);
    assert(f.vop[0] == 0x48004 && (f.vop[0x1810 / 4] & 1) && !(f.vop[0xe00 / 4] >> 31));
    assert(f.dsi[0x18 / 4] == 3 && f.dsi[0x300 / 4] == 0x50 && !p.host.ready);
    assert(display_pipeline_stop(&p) == 0 && !p.phase && !f.light && !f.phy && !f.panel &&
           f.stopped);
    f = (struct fake){.mode_fail = 1};
    assert(display_pipeline_start(&p, &b, &c) == -3 && !p.phase && !f.light && !f.phy && !f.panel &&
           f.stopped);
    f = (struct fake){.mode_fail = 1, .cleanup_fail = 1};
    assert(display_pipeline_start(&p, &b, &c) == -4 && p.phase && p.last_error == -3 &&
           p.cleanup_error == -4);
    return 0;
}

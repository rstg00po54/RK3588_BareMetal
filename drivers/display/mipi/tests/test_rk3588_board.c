#include <assert.h>
#include "rk3588_board.h"
struct fake
{
    uintptr_t addr[256];
    uint32_t val[256];
    unsigned n, writes;
    unsigned claim_fail, quiesce_fail, claimed, quiesced, prepared, panel, light, cleaned;
};
static unsigned slot(struct fake *f, uintptr_t a)
{
    for (unsigned i = 0; i < f->n; i++)
        if (f->addr[i] == a)
            return i;
    assert(f->n < 256);
    f->addr[f->n] = a;
    return f->n++;
}
static void set(struct fake *f, uintptr_t a, uint32_t v)
{
    f->val[slot(f, a)] = v;
}
static int rd(void *p, uintptr_t a, uint32_t *v)
{
    struct fake *f = p;
    *v = f->val[slot(f, a)];
    return 0;
}
static int wr(void *p, uintptr_t a, uint32_t v)
{
    struct fake *f = p;
    unsigned i = slot(f, a);
    f->writes++;
    if ((a >= 0xfd7c0000u && a < 0xfd800000u) || (a >= 0xfd5a4000u && a < 0xfd5a4010u) ||
        a == 0xfd5e8000u)
    {
        uint32_t m = v >> 16;
        f->val[i] = (f->val[i] & ~m) | (v & m);
    }
    else
        f->val[i] = v;
    if (a == 0xfde20018u)
        set(f, 0xfde2001cu, v);
    if (a == 0xfdd97e08u && v == 1)
        set(f, 0xfdd97e04u, 24);
    if (a == 0xfdd97f08u && v == 1)
        set(f, 0xfdd97f04u, 24);
    return 0;
}
static void delay(void *p, unsigned us)
{
    (void)p;
    (void)us;
}
static int claim(void *p, const struct display_config *c)
{
    struct fake *f = p;
    assert(c->port == 0);
    f->claimed++;
    return f->claim_fail ? -7 : 0;
}
static int prepare(void *p, const struct display_config *c)
{
    struct fake *f = p;
    assert(c->fb.dma == 0x10000000u);
    f->prepared++;
    return 0;
}
static int panel(void *p, int on)
{
    ((struct fake *)p)->panel = (unsigned)on;
    return 0;
}
static int light(void *p, int on)
{
    ((struct fake *)p)->light = (unsigned)on;
    return 0;
}
static int clean(void *p, void *buf, size_t n)
{
    struct fake *f = p;
    assert(n == 128 && ((uint32_t *)buf)[0] == 0xffffffffu);
    f->cleaned++;
    return 0;
}
static int quiesce(void *p)
{
    struct fake *f = p;
    f->quiesced++;
    return f->quiesce_fail ? -8 : 0;
}
static void setup(struct fake *f)
{
    *f = (struct fake){0};
    set(f, 0xfd7c0280u, (1u << 2) | (1u << 4));
    set(f, 0xfd7c01c0u, 200);
    set(f, 0xfd7c01c4u, 2 | (1u << 6));
    set(f, 0xfd7c01d8u, 1u << 15);
    set(f, 0xfd7c0160u, 160);
    set(f, 0xfd7c0164u, 3 | (1u << 6));
    set(f, 0xfd7c0178u, 1u << 15);
    for (unsigned i = 0; i < 4; i++)
        set(f, 0xfdd90c00u + 0x100 * i, 0x80000000u);
    set(f, 0xfdd97e04u, 25);
    set(f, 0xfdd97f04u, 25);
    set(f, 0xfd8d8290u, 1u << 16);
    set(f, 0xfeda0140u, 1);
}
int main(void)
{
    struct fake f;
    setup(&f);
    const struct rk_board_ops o = {&f, rd, wr, delay, claim, prepare, panel, light, clean, quiesce};
    struct rk3588_board b = {0};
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
    f.claim_fail = 1;
    assert(rk3588_board_start(&b, &o, &c) < 0 && b.stage == RK_BOARD_CLAIM && b.stage_error == -7);
    assert(!f.writes && f.quiesced == 1 && !b.claim_attempted);
    setup(&f);
    set(&f, 0xfd7c0178u, 0);
    assert(rk3588_board_start(&b, &o, &c) < 0 && b.stage == RK_BOARD_PLL && !f.writes);
    setup(&f);
    set(&f, 0xfd7c0ad4u, 1u << 3);
    assert(rk3588_board_start(&b, &o, &c) < 0 && b.stage == RK_BOARD_PREFLIGHT && !f.prepared);
    setup(&f);
    set(&f, 0xfdd97f04u, 27);
    assert(rk3588_board_start(&b, &o, &c) < 0 && b.stage == RK_BOARD_MMU && !f.panel);
    setup(&f);
    assert(rk3588_board_start(&b, &o, &c) == 0 && b.stage == RK_BOARD_RUNNING);
    assert(f.prepared && f.cleaned && f.panel && f.light && b.mmio.authorized);
    assert(rk3588_board_start(&b, &o, &c) < 0);
    f.quiesce_fail = 1;
    assert(rk3588_board_stop(&b) == -4 && b.pipe.phase && b.claim_attempted);
    f.quiesce_fail = 0;
    assert(rk3588_board_stop(&b) == 0 && !b.pipe.phase && !b.claim_attempted && !b.mmio.authorized);
    return 0;
}

#include "post528_scan_boundary.h"
#include <assert.h>
#include <stdio.h>
struct pair
{
    uintptr_t a;
    uint32_t v;
};
struct mock
{
    struct pair r[64], w[64];
    unsigned n, nw, delays;
};
static void set(struct mock *m, uintptr_t a, uint32_t v)
{
    for (unsigned j = 0; j < m->n; j++)
        if (m->r[j].a == a)
        {
            m->r[j].v = v;
            return;
        }
    assert(m->n < 64);
    m->r[m->n++] = (struct pair){a, v};
}
static uint32_t rd(void *ctx, uintptr_t a)
{
    struct mock *m = ctx;
    for (unsigned j = 0; j < m->n; j++)
        if (m->r[j].a == a)
            return m->r[j].v;
    return 0;
}
static void wr(void *ctx, uintptr_t a, uint32_t v)
{
    struct mock *m = ctx;
    assert(m->nw < 64);
    m->w[m->nw++] = (struct pair){a, v};
    set(m, a, v);
}
static void delay(void *ctx, unsigned us)
{
    struct mock *m = ctx;
    m->delays += us;
}
static void check(struct mock *m, unsigned j, uintptr_t a, uint32_t v)
{
    assert(j < m->nw && m->w[j].a == a && m->w[j].v == v);
}
int main(void)
{
    for (unsigned ch = 0; ch < 4; ch++)
    {
        uintptr_t b = 0xf7000000UL + ch * 0x1000000UL, c = b + 0x10000,
                  p = 0xfe0c0000UL + ch * 0x10000UL, g = ch < 2 ? 0xfd59c000UL : 0xfd59d000UL,
                  gc = g + 0x30 * (ch & 1), gs = g + 0x130 + 4 * (ch & 1);
        struct mock m = {0};
        struct cold_io i = {&m, rd, wr, delay};
        struct post528_scan_saved s = {0};
        set(&m, c + 0x180, 0x210);
        set(&m, c + 0x14, 1);
        set(&m, gc + 0x18, 0xffff0004);
        set(&m, gc + 4, 0x1f0017);
        set(&m, gc + 0x24, 0x2fff2fff);
        set(&m, gs, 0x40004000);
        set(&m, b + 8, 0x060a1817);
        set(&m, b + 0x580, 0x07110204);
        set(&m, c + 0x280, 0x20000000);
        set(&m, p + 4, 0x20);
        set(&m, p + 0xb0, 0x2ef61);
        set(&m, p + 8, 0x800000);
        assert(!post528_scan_pause(&i, ch, 3, &s) && m.nw == 4);
        check(&m, 0, c + 0x180, 0);
        check(&m, 1, gc + 4, 0x1f0000);
        check(&m, 2, gc + 0x24, 0x2fff0fff);
        check(&m, 3, gs, 0x40000000);
        assert(!post528_scan_shell(&i, ch) && m.nw == 18);
        const struct pair shell[] = {
            {c + 0x280, 0xa0000000}, {c + 0x208, 1},      {c + 0x208, 0x11},
            {p + 4, 0x20},           {p + 0x50, 0},       {p + 0xb0, 0x82ef61},
            {p + 8, 0x800000},       {p + 0xb0, 0x2ef61}, {p + 0x160, 0},
            {p + 0x50, 0x1000000},   {p + 0x50, 0},       {c + 0x280, 0x20000000},
            {c + 0x208, 0x10},       {c + 0x208, 0}};
        for (unsigned j = 0; j < 14; j++)
            check(&m, 4 + j, shell[j].a, shell[j].v);
        assert(m.delays == 1);
        assert(post528_scan_resume(&i, (ch + 1) % 4, &s) == COLD_BAD_ARG && m.nw == 18);
        assert(!post528_scan_resume(&i, ch, &s) && m.nw == 23 && !s.active);
        check(&m, 18, gc + 0x18, 0xffff0004);
        check(&m, 19, gc + 4, 0x1f0017);
        check(&m, 20, gc + 0x24, 0x2fff2fff);
        check(&m, 21, gs, 0x40004000);
        check(&m, 22, c + 0x180, 0x210);
        m = (struct mock){0};
        s = (struct post528_scan_saved){0};
        assert(post528_scan_pause(&i, ch, 2, &s) == COLD_TIMEOUT && m.nw == 1 && s.active == 1);
        assert(post528_scan_resume(&i, ch, &s) == COLD_BAD_ARG && m.nw == 1);
    }
    puts("scan boundary: four channel mappings, 23 ordered writes each, timeout and channel guards "
         "PASS");
}

#include "vendor1848_delay.h"
#include <assert.h>
#include <stdio.h>
#define H 0x100000ull
#define R 0x102000ull
#define T 0x104000ull
struct mock
{
    uint32_t phy[1024], ctl[0x20000 / 4], hash;
    unsigned n, w, delays, positive, points, timeout;
};
static void event(struct mock *m, unsigned w, uint64_t a, uint32_t v)
{
    m->n++;
    m->w += w;
    m->hash = (m->hash ^ w) * 16777619u;
    m->hash = (m->hash ^ (uint32_t)a) * 16777619u;
    m->hash = (m->hash ^ v) * 16777619u;
}
static uint32_t rd(void *x, uint64_t a)
{
    struct mock *m = x;
    uint32_t v;
    if (a == R)
        return 1;
    if (a == R + 0x1b0 || a == T)
        return 1848;
    if (a == R + 0x1b4)
        return 8;
    if (a == T + 0x44)
        return 19;
    if (a == T + 0x1ec)
        return 16;
    if (a >= 0xfe0c0000 && a < 0xfe0c1000)
    {
        unsigned o = a - 0xfe0c0000;
        v = m->phy[o / 4];
        if (o == 0xa24 && (v & 1) && !m->timeout)
            v |= 2;
        if (o == 0xa24 && m->timeout)
            v &= ~2u;
        if (o == 0x684 && (v & 6))
            v |= 1;
        if (o == 0x69c)
            v = 0x10001;
        if (o == 0x6a0)
            v = 0x20002;
        if (o >= 0x1f0 && o <= 0x254)
            v = o == 0x254 ? 0 : 0xe000d8;
        if (m->positive && m->points <= 15)
        {
            unsigned base = o < 0x614 ? 0x190 : 0x614;
            if (o >= base && o <= base + 84 && (o - base) % 12 == 0)
            {
                int j = (o - base) / 12, k = (m->phy[0xb00 / 4] >> 15) & 7,
                    f = (m->phy[0xb00 / 4] >> 11) & 7;
                int dl = k - (j + 2) % 8, df = f - (j + 3) % 8, dh = k - (j + 5) % 8,
                    dg = f - (j + 1) % 8;
                if (dl < 0)
                    dl = -dl;
                if (df < 0)
                    df = -df;
                if (dh < 0)
                    dh = -dh;
                if (dg < 0)
                    dg = -dg;
                v = (uint32_t)(100 + (base == 0x190 ? 40 - dl * 3 - df * 2 : 0)) |
                    ((uint32_t)(120 + (base == 0x190 ? 40 - dh * 3 - dg * 2 : 0)) << 16);
            }
        }
    }
    else
    {
        assert(a >= 0xf7000000 && a < 0xf7020000);
        v = m->ctl[(a - 0xf7000000) / 4];
    }
    event(m, 0, a, v);
    return v;
}
static void wr(void *x, uint64_t a, uint32_t v)
{
    struct mock *m = x;
    if (a >= 0xfe0c0000 && a < 0xfe0c1000)
    {
        m->phy[(a - 0xfe0c0000) / 4] = v;
        if (a == 0xfe0c0b00)
            m->points++;
    }
    else
    {
        assert(a >= 0xf7000000 && a < 0xf7020000);
        m->ctl[(a - 0xf7000000) / 4] = v;
    }
    event(m, 1, a, v);
}
static uint64_t rq(void *x, uint64_t a)
{
    (void)x;
    if (a == H)
        return 0xf7000000;
    if (a == H + 8)
        return 0xfe0c0000;
    if (a == R + 0x230)
        return T;
    assert(0);
    return 0;
}
static void delay(void *x, uint32_t us)
{
    struct mock *m = x;
    assert(us == 1);
    m->delays++;
}
int main(void)
{
    for (unsigned mode = 0; mode < 3; mode++)
    {
        struct mock m = {.hash = 2166136261u, .positive = mode == 1, .timeout = mode == 2};
        m.ctl[0x10280 / 4] = 0x20000000;
        const uint32_t seed[][2] = {{0xb8, 0x738},      {0xb0, 0x2ef60},   {4, 0x10420028},
                                    {0x14, 0x400aaf},   {0x10, 0x800},     {8, 0x100000},
                                    {0x688, 0x1400100}, {0x160, 0x7e},     {0xa24, 2},
                                    {0xaec, 0x8d000},   {0x6a4, 0x130000}, {0x684, 1}};
        for (unsigned i = 0; i < sizeof seed / sizeof seed[0]; i++)
            m.phy[seed[i][0] / 4] = seed[i][1];
        for (unsigned j = 0; j < 16; j++)
            m.phy[(0xb00 + 4 * j) / 4] = 0x200;
        dfs_prepare_io io = {&m, rd, wr, rq, 0};
        dfs_native s = {&io, delay, 0x105000, 24000000, 8, 0};
        struct vendor1848_delay_result o;
        int rc = vendor1848_delay_scan(&s, H, R, 0, &o);
        printf("rc=%d stage=%u candidates=%u zero=%u events=%u writes=%u hash=%08x\n", rc, o.stage,
               o.candidates, o.zero_scores, m.n, m.w, m.hash);
        if (mode == 2)
        {
            assert(rc == -2 && o.stage == 1 && !o.candidates && m.points == 1);
            continue;
        }
        assert(!rc && o.stage == 5 && o.candidates == 15 && o.zero_scores == (mode == 1 ? 0 : 16));
        assert(m.n == 2073 && m.w == 768 && m.hash == (mode == 1 ? 0x8a2677f4 : 0xa99f7a24));
        static const uint32_t positive[16] = {0x10200, 0x18200, 0x20200, 0x28200, 0x30200, 0x38200,
                                              0xa00,   0x1200,  0x28200, 0x30200, 0x38200, 0x2200,
                                              0x2a00,  0x3200,  0x3a00,  0x20200};
        for (unsigned j = 0; j < 16; j++)
            assert(m.phy[(0xb00 + 4 * j) / 4] == (mode == 1 ? positive[j] : 0x200));
    }
    puts("PASS two original trace fixtures and bounded timeout");
}

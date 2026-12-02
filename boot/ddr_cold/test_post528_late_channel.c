#include "post528_late.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
struct reg
{
    uintptr_t a;
    uint32_t v;
};
struct mock
{
    struct reg r[256];
    unsigned n, nw, model, ch, samples, trace, fail;
    uint32_t hash;
};
static void set(struct mock *m, uintptr_t a, uint32_t v)
{
    for (unsigned j = 0; j < m->n; j++)
        if (m->r[j].a == a)
        {
            m->r[j].v = v;
            return;
        }
    assert(m->n < 256);
    m->r[m->n++] = (struct reg){a, v};
}
static uint32_t get(struct mock *m, uintptr_t a)
{
    for (unsigned j = 0; j < m->n; j++)
        if (m->r[j].a == a)
            return m->r[j].v;
    return 0;
}
static uint32_t rd(void *ctx, uintptr_t a)
{
    struct mock *m = ctx;
    uintptr_t p = 0xfe0c0000UL + m->ch * 0x10000UL, c = 0xf7010000UL + m->ch * 0x1000000UL;
    unsigned o = (unsigned)(a - p);
    uint32_t v = get(m, a);
    if (a == c + 0x14)
        return 1;
    if (a == p + 0xb4)
        return 0x5dfc01ff;
    if (a == p + 0xa24 && v & 1)
        return m->fail ? 0 : v | 2;
    if (o >= 0x1f0 && o <= 0x254)
        return o == 0x254 ? 0 : 0x00e000d8;
    int isA = o >= 0x190 && o <= 0x1e4 && (o - 0x190) % 12 == 0,
        isB = o >= 0x614 && o <= 0x668 && (o - 0x614) % 12 == 0;
    if (isA || isB)
    {
        unsigned first = m->samples++ < 480;
        if (!m->model)
            return 0;
        v = get(m, p + (first ? 0xb48 : 0xb00));
        int k = (v >> 15) & 7, f = (v >> 11) & 7, j = (o - (isA ? 0x190 : 0x614)) / 12;
        unsigned lo = 100 + (isA ? 40 - abs(k - (j + 2) % 8) * 3 - abs(f - (j + 3) % 8) * 2 : 0),
                 hi = 120 + (isA ? 40 - abs(k - (j + 5) % 8) * 3 - abs(f - (j + 1) % 8) * 2 : 0);
        return lo | (hi << 16);
    }
    return v;
}
static void wr(void *ctx, uintptr_t a, uint32_t v)
{
    struct mock *m = ctx;
    set(m, a, v);
    m->nw++;
    uint32_t x[2] = {(uint32_t)a, v};
    for (unsigned j = 0; j < 2; j++)
        for (unsigned k = 0; k < 4; k++)
            m->hash = (m->hash ^ ((x[j] >> (8 * k)) & 255U)) * 16777619U;
    if (m->trace)
        printf("W %08x %08x\n", (unsigned)a, v);
}
static void delay(void *ctx, unsigned us)
{
    (void)ctx;
    (void)us;
}
static void seed(struct mock *m)
{
    unsigned ch = m->ch;
    uintptr_t b = 0xf7000000UL + ch * 0x1000000UL, c = b + 0x10000,
              p = 0xfe0c0000UL + ch * 0x10000UL, g = ch < 2 ? 0xfd59c000UL : 0xfd59d000UL,
              gc = g + 0x30 * (ch & 1), gs = g + 0x130 + 4 * (ch & 1);
    set(m, p + 4, 0x20);
    set(m, p + 8, 0x800000);
    set(m, p + 0x14, 0x2f);
    set(m, p + 0xb0, 0x2ef61);
    set(m, p + 0xb8, 0x210);
    set(m, p + 0xa24, 2);
    set(m, b + 8, 0x060a1817);
    set(m, b + 0x580, 0x07110204);
    set(m, c + 0x180, 0x210);
    set(m, c + 0x280, 0x20000000);
    set(m, gc + 4, 0x1f0017);
    set(m, gc + 0x18, 0xffff0004);
    set(m, gc + 0x24, 0x2fff2fff);
    set(m, gs, 0x40004000);
}
int main(int argc, char **argv)
{
    static const uint32_t hash[2][4] = {{0x94b5c23a, 0xa2575f1b, 0xa4a69108, 0xec612251},
                                        {0xd6281ca2, 0xba775d63, 0x433f2c40, 0xfe37d799}};
    for (unsigned model = 0; model < 2; model++)
        for (unsigned ch = 0; ch < 4; ch++)
        {
            struct mock m = {.model = model,
                             .ch = ch,
                             .hash = 2166136261U,
                             .trace = argc > 1 && atoi(argv[1]) == (int)model};
            struct cold_io i = {&m, rd, wr, delay};
            struct post528_late_result r = {0};
            seed(&m);
            int rc = post528_late_channel(&i, ch, 4, &r);
            printf("model %u ch %u rc %d stage %u writes %u samples %u hash %08x\n", model, ch, rc,
                   r.stage, m.nw, m.samples, m.hash);
            fflush(stdout);
            assert(!rc && r.stage == 7 && m.nw == 974 && m.samples == 960 &&
                   m.hash == hash[model][ch] && r.mode8.period == 511);
        }
    struct mock m = {.fail = 1};
    struct cold_io i = {&m, rd, wr, delay};
    struct post528_late_result r = {0};
    seed(&m);
    assert(post528_late_channel(&i, 0, 2, &r) == COLD_TIMEOUT && r.stage == 5);
    assert(get(&m, 0xf7010180) == 0); /* no resume after failure */
    puts("late: 8 full channel cases, mode8 timeout stops before resume PASS");
}

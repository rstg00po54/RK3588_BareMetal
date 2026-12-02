#include "post528_50bc.h"
#include <assert.h>
#include <stdio.h>
#include <inttypes.h>
struct entry
{
    uintptr_t a;
    uint32_t v;
};
struct mock
{
    struct entry r[256];
    unsigned n, nw, badmr;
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
    m->r[m->n++] = (struct entry){a, v};
}
static uint32_t rd(void *ctx, uintptr_t a)
{
    struct mock *m = ctx;
    if (a >= 0xf7000000UL && a < 0xfb000000UL)
    {
        unsigned o = (a - 0xf7000000UL) % 0x1000000UL;
        if (o == 0x10090)
            return 0x10000;
        if (o == 0x10094)
            return m->badmr ? 0 : 0x12;
        if (o == 0x10c84)
            return 1;
    }
    for (unsigned j = 0; j < m->n; j++)
        if (m->r[j].a == a)
        {
            uint32_t v = m->r[j].v;
            return (a >= 0xf7000000UL && a < 0xfb000000UL &&
                    (a - 0xf7000000UL) % 0x1000000UL == 0x10080)
                       ? v & 0x7fffffffU
                       : v;
        }
    return 0;
}
static void wr(void *ctx, uintptr_t a, uint32_t v)
{
    struct mock *m = ctx;
    set(m, a, v);
    m->nw++;
    printf("W %08" PRIxPTR " %08" PRIx32 "\n", a, v);
}
static void delay(void *ctx, unsigned us)
{
    (void)ctx;
    (void)us;
}
int main(void)
{
    struct mock m = {0};
    struct cold_io i = {&m, rd, wr, delay};
    struct lp4x_geo geo[4] = {0};
    static const uint32_t g[] = {1, 10, 3, 1, 1, 0, 16, 0, 0, 0, 16, 0};
    for (unsigned ch = 0; ch < 4; ch++)
    {
        for (unsigned j = 0; j < 12; j++)
            geo[ch].g[j] = g[j];
        uintptr_t b = 0xf7000000UL + ch * 0x1000000UL;
        set(&m, b + 0x10000, 0x01080002);
        set(&m, b + 8, 0x060a1817);
        set(&m, b + 0x580, 0x07110204);
        set(&m, b + 0x604, 0xc9);
        set(&m, b + 0x38, 0x1600cd);
        set(&m, b + 0x608, 0x300000);
        set(&m, b + 0x10200, 0x136);
    }
    assert(!post528_50bc_reference(&i, geo, 4) && m.nw == 118);
    geo[0].g[6] = 17;
    assert(post528_50bc_reference(&i, geo, 4) == COLD_BAD_ARG && m.nw == 118);
    return 0;
}

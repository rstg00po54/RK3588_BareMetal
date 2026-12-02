#include "cold_steps.h"
#include <assert.h>
#include <stdio.h>
int post528_grf(const struct cold_io *, unsigned);
int lp4x_posttrain_grf(uint32_t, uint32_t, uint32_t *);
struct mock
{
    unsigned nw;
    uint32_t g[4];
    uintptr_t fail;
    unsigned drop;
};
static uintptr_t gaddr(unsigned ch)
{
    return (ch < 2 ? 0xfd59c000UL : 0xfd59d000UL) + 0x30 * (ch & 1) + 0x18;
}
static uint32_t rd(void *v, uintptr_t a)
{
    struct mock *m = v;
    uint32_t x = 0;
    for (unsigned ch = 0; ch < 4; ch++)
        if (a == gaddr(ch))
            return m->g[ch] ^ (a == m->fail);
    assert(a >= 0xf7000000UL && a < 0xfb000000UL);
    switch (a & 0xffffffUL)
    {
        case 0x10000:
            x = 0x01080002;
            break;
        case 0x10014:
            x = 1;
            break;
        case 0x10008:
            x = 0;
            break;
        case 8:
            x = 0x060a1817;
            break;
        case 0x580:
            x = 0x07110204;
            break;
        default:
            assert(0);
    }
    return x ^ (a == m->fail);
}
static void wr(void *v, uintptr_t a, uint32_t x)
{
    struct mock *m = v;
    assert(x == 0xffff0004 && m->nw < 4 && a == gaddr(m->nw));
    if (!m->drop)
        m->g[m->nw] = x & 0xffff;
    m->nw++;
}
int main(void)
{
    struct mock m = {0};
    struct cold_io io = {&m, rd, wr, 0};
    uint32_t v;
    assert(!lp4x_posttrain_grf(0x10202c2c, 0x072d020e, &v) && v == 6);
    assert(!lp4x_posttrain_grf(0x060a1817, 0x07110204, &v) && v == 4);
    assert(!post528_grf(&io, 15) && m.nw == 4);
    unsigned n = 0;
    const unsigned offsets[] = {0x10000, 0x10014, 0x10008, 8, 0x580};
    for (unsigned ch = 0; ch < 4; ch++)
    {
        for (unsigned j = 0; j < 5; j++)
        {
            m = (struct mock){.fail = 0xf7000000UL + ch * 0x1000000UL + offsets[j]};
            assert(post528_grf(&io, 15) == COLD_BAD_ARG && !m.nw);
            n++;
        }
        m = (struct mock){.fail = gaddr(ch)};
        assert(post528_grf(&io, 15) == COLD_BAD_ARG && !m.nw);
        n++;
    }
    m = (struct mock){0};
    assert(post528_grf(&io, 7) == COLD_BAD_ARG && !m.nw);
    m = (struct mock){.drop = 1};
    assert(post528_grf(&io, 15) == -8 && m.nw == 1);
    printf("post528 GRF: vendor=6 cold=4; 4 ordered writes; %u input faults; dropped write PASS\n",
           n);
}

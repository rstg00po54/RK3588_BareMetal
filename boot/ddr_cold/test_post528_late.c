#include "cold_steps.h"
#include <assert.h>
#include <stdio.h>
int post528_late(const struct cold_io *, unsigned);
struct mock
{
    unsigned n, drop;
    uintptr_t bad;
    uint32_t cru[6], phy[4], grf[4];
};
static const uintptr_t addrs[] = {0xfd7c0850, 0xfd7c0854, 0xfd7c085c, 0xfd7c0860, 0xfd7c0850,
                                  0xfd7c0854, 0xfd7c085c, 0xfd7c0860, 0xfd7c0858, 0xfd7c0864,
                                  0xfe0c0018, 0xfd59c01c, 0xfe0d0018, 0xfd59c04c, 0xfe0e0018,
                                  0xfd59d01c, 0xfe0f0018, 0xfd59d04c};
static const uint32_t words[] = {0x22012201, 0x00200020, 0x22012201, 0x00200020, 0x88048804,
                                 0x00800080, 0x88048804, 0x00800080, 0x00630063, 0x00630063,
                                 0xc5440,    0xf000f,    0xc5440,    0xf000f,    0xc5440,
                                 0xf000f,    0xc5440,    0xf000f};
static struct mock fresh(void)
{
    return (struct mock){.cru = {0, 0, 0x200, 0, 0, 0x200},
                         .phy = {0xc4440, 0xc4440, 0xc4440, 0xc4440},
                         .grf = {0x10, 0x10, 0x10, 0x10}};
}
static uint32_t *slot(struct mock *m, uintptr_t a)
{
    if (a >= 0xfd7c0850 && a <= 0xfd7c0864)
        return &m->cru[(a - 0xfd7c0850) / 4];
    for (unsigned ch = 0; ch < 4; ch++)
    {
        if (a == addrs[10 + ch * 2])
            return &m->phy[ch];
        if (a == addrs[11 + ch * 2])
            return &m->grf[ch];
    }
    return 0;
}
static uint32_t rd(void *v, uintptr_t a)
{
    struct mock *m = v;
    uint32_t *p = slot(m, a), x = 0;
    if (p)
        x = *p;
    else
    {
        assert(a >= 0xf7000000 && a < 0xfb000000);
        switch (a & 0xffffff)
        {
            case 0x10000:
                x = 0x01080002;
                break;
            case 0x10008:
                x = 0;
                break;
            case 0x10014:
            case 0x10514:
            case 0x20090:
                x = 1;
                break;
            default:
                assert(0);
        }
    }
    return x ^ (m->bad == a ? 1 : 0);
}
static void wr(void *v, uintptr_t a, uint32_t x)
{
    struct mock *m = v;
    assert(m->n < 18 && a == addrs[m->n] && x == words[m->n]);
    unsigned n = ++m->n;
    uint32_t *p = slot(m, a);
    assert(p);
    if (m->drop == n)
        return;
    if (a >= 0xfe0c0000 && a <= 0xfe0f0018)
        *p = x;
    else
    {
        *p = (*p & ~(x >> 16)) | (x & (x >> 16));
    }
}
int main(void)
{
    struct mock m = fresh();
    struct cold_io i = {&m, rd, wr, 0};
    assert(!post528_late(&i, 15) && m.n == 18);
    unsigned reject = 0;
    for (unsigned j = 0; j < 6; j++)
    {
        m = fresh();
        m.bad = 0xfd7c0850 + 4 * j;
        assert(post528_late(&i, 15) == COLD_BAD_ARG && !m.n);
        reject++;
    }
    const unsigned offs[] = {0x10000, 0x10008, 0x10014, 0x10514, 0x20090};
    for (unsigned ch = 0; ch < 4; ch++)
    {
        for (unsigned j = 0; j < 5; j++)
        {
            m = fresh();
            m.bad = 0xf7000000UL + ch * 0x1000000UL + offs[j];
            assert(post528_late(&i, 15) == COLD_BAD_ARG && !m.n);
            reject++;
        }
        for (unsigned j = 0; j < 2; j++)
        {
            m = fresh();
            m.bad = addrs[10 + 2 * ch + j];
            assert(post528_late(&i, 15) == COLD_BAD_ARG && !m.n);
            reject++;
        }
    }
    for (unsigned n = 1; n <= 18; n++)
    {
        m = fresh();
        m.drop = n;
        assert(post528_late(&i, 15) == -8);
        assert(m.n == (n <= 10 ? 10 : (n + 1) & ~1U));
    }
    m = fresh();
    assert(post528_late(&i, 7) == COLD_BAD_ARG && !m.n);
    printf("ce24: 18 ordered writes; %u bad preconditions; 18 dropped writes PASS\n", reject);
}

#include "vendor1848_set.h"
#include <assert.h>
#include <stdio.h>
struct mock
{
    uint64_t phy, ctl;
    uint32_t p3ec, p50, m80, m84;
    unsigned n, w, delay, fail;
    uint32_t hash;
};
static void add(struct mock *m, uint32_t v)
{
    m->hash = (m->hash ^ v) * 16777619u;
}
static void event(struct mock *m, unsigned wr, uint64_t a, uint32_t v)
{
    m->n++;
    m->w += wr;
    add(m, wr);
    add(m, (uint32_t)a);
    add(m, v);
}
static uint32_t rd(void *x, uint64_t a)
{
    struct mock *m = x;
    uint32_t v;
    if (a == m->phy + 0xb8)
        v = 0;
    else if (a == m->phy + 0x3ec)
        v = m->p3ec;
    else if (a == m->phy + 0x50)
        v = m->p50;
    else if (a == m->ctl + 0x10080)
        v = m->m80 & 0x7fffffff;
    else if (a == m->ctl + 0x10090)
        v = m->fail ? 1 : 0;
    else
    {
        assert(0);
        v = 0;
    }
    event(m, 0, a, v);
    return v;
}
static void wr(void *x, uint64_t a, uint32_t v)
{
    struct mock *m = x;
    if (a == m->phy + 0x3ec)
        m->p3ec = v;
    else if (a == m->phy + 0x50)
        m->p50 = v;
    else if (a == m->ctl + 0x10080)
        m->m80 = v;
    else if (a == m->ctl + 0x10084)
        m->m84 = v;
    else
        assert(0);
    event(m, 1, a, v);
}
static uint64_t rq(void *x, uint64_t a)
{
    (void)x;
    (void)a;
    assert(0);
    return 0;
}
static void delay(void *x, uint32_t us)
{
    struct mock *m = x;
    assert(us == 1);
    m->delay++;
}
int main(void)
{
    uint32_t total = 2166136261u;
    unsigned events = 0;
    for (unsigned k = 0; k < 256; k++)
    {
        unsigned type = 7 + (k & 1), dram = (k >> 1) & 1, ch = (k >> 2) & 3,
                 rank = (unsigned[]){0, 1, 3}[(k >> 4) % 3];
        uint32_t value = (k * 47) % 801;
        struct mock m = {.phy = 0xfe0c0000ull + ch * 0x10000ull,
                         .ctl = 0xf7000000ull + ch * 0x1000000ull,
                         .p3ec = 0xabcd1234u ^ k,
                         .p50 = 0x234567,
                         .hash = 2166136261u};
        dfs_prepare_io io = {&m, rd, wr, rq, 0};
        dfs_native s = {&io, delay, 0xff012000, 24000000, 8, 0};
        uint32_t actual = 0;
        assert(!vendor1848_set_voltage(&s, type, ch, rank, dram, value, &actual));
        assert(m.n == (dram ? 14 : 7) && m.w == (dram ? 6 : 3) && m.delay == (dram ? 0 : 1));
        total = (total ^ actual) * 16777619u;
        total = (total ^ m.hash) * 16777619u;
        events += m.n;
        if (dram)
        {
            m.fail = 1;
            m.n = m.w = 0;
            actual = 0xdead;
            assert(vendor1848_set_voltage(&s, type, ch, rank, dram, value, &actual) == -2 &&
                   m.w == 0 && actual == 0xdead);
        }
        m.n = 0;
        assert(vendor1848_set_voltage(&s, type, 4, rank, dram, value, &actual) == -1 && !m.n);
    }
    printf("256 cases, %u events, FNV %08x PASS\n", events, total);
}

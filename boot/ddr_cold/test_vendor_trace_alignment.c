#include "probe528.h"
#include <assert.h>
#include <stdio.h>
struct reg
{
    uintptr_t a;
    uint32_t v;
};
struct mock
{
    struct reg r[1024];
    unsigned n, writes, mrr, pulses;
};
static uint32_t get(struct mock *m, uintptr_t a)
{
    for (unsigned j = 0; j < m->n; j++)
        if (m->r[j].a == a)
            return m->r[j].v;
    return 0;
}
static void set(struct mock *m, uintptr_t a, uint32_t v)
{
    for (unsigned j = 0; j < m->n; j++)
        if (m->r[j].a == a)
        {
            m->r[j].v = v;
            return;
        }
    assert(m->n < 1024);
    m->r[m->n++] = (struct reg){a, v};
}
static uintptr_t p(unsigned ch)
{
    return 0xfe0c0000UL + ch * 0x10000UL;
}
static uintptr_t c(unsigned ch)
{
    return 0xf7010000UL + ch * 0x1000000UL;
}
static uint32_t rd(void *x, uintptr_t a)
{
    struct mock *m = x;
    uint32_t v = get(m, a);
    for (unsigned ch = 0; ch < 4; ch++)
    {
        if (a == c(ch) + 0xc84)
            return 1;
        if (a == p(ch) + 0xb4)
            return 0x5dfc01ff;
        if (a == p(ch) + 0xa24 && (v & 1))
            return v | 2;
        for (unsigned j = 0; j < 10; j++)
            if (a == p(ch) + 0x1f0 + (j == 9 ? 0x64 : 12 * j))
                return j == 9 ? 0 : 0xe000d8;
    }
    return v;
}
static void wr(void *x, uintptr_t a, uint32_t v)
{
    struct mock *m = x;
    m->writes++;
    set(m, a, v);
    for (unsigned ch = 0; ch < 4; ch++)
        if (a == p(ch) + 0x50 && (v & 0x1000000))
            m->pulses++;
}
static void delay(void *x, unsigned us)
{
    (void)x;
    assert(us == 1);
}
/* Stub the full first pass and geometry. Actual CA and MODE8 functions run. */
int cold_first528(const struct cold_io *i, unsigned polls, struct first528_result *r)
{
    (void)polls;
    struct mock *m = i->ctx;
    for (unsigned ch = 0; ch < 4; ch++)
    {
        set(m, p(ch), 0x4400500a);
        set(m, p(ch) + 0xb0, 0x2002ef7f);
        set(m, p(ch) + 0xb8, 0x210);
        set(m, c(ch) - 0x10000 + 0x508, 0x5c);
        set(m, c(ch) - 0x10000 + 0x50c, 0x5d);
    }
    r->stage = F528_DONE;
    return 0;
}
int lp4x_geometry528(const struct lp4x_probe *x, struct lp4x_geo *g)
{
    assert(x->mr8_rank0 == 0x12);
    g->g[0] = 1;
    return 0;
}
int cold_mrw_fragment(const struct cold_io *i, unsigned ch, unsigned rank, unsigned mr,
                      unsigned value, unsigned polls)
{
    (void)i;
    (void)ch;
    (void)rank;
    (void)mr;
    (void)value;
    (void)polls;
    return 0;
}
int cold_mrr_fragment(const struct cold_io *i, unsigned ch, unsigned rank, unsigned mr,
                      unsigned polls, uint8_t *v)
{
    (void)polls;
    struct mock *m = i->ctx;
    m->mrr++;
    unsigned d = (get(m, p(ch) + 0xa2c) >> 6) & 31;
    *v = mr == 12   ? (rank == 2           ? 0
                       : d >= 8 && d <= 18 ? 0x5c
                                           : 0)
         : mr == 14 ? 0x5d
         : mr == 8  ? 0x12
                    : 1; /* Model exactly four command writes. */
    wr(m, c(ch) + 0x80, 0x01000030);
    wr(m, c(ch) + 0x80, (rank << 4) | 1);
    wr(m, c(ch) + 0x84, mr << 8);
    wr(m, c(ch) + 0x80, 0x80000000 | (rank << 4) | 1);
    return 0;
}
int main(void)
{
    struct mock m = {0};
    struct cold_io i = {&m, rd, wr, delay};
    struct probe528_result r;
    assert(!cold_probe528(&i, 4, &r) && r.candidate_mask == 15);
    unsigned a = m.writes, b = m.mrr, pulses = m.pulses;
    for (unsigned ch = 0; ch < 4; ch++)
    {
        struct cold_ca_result ca;
        struct cold_mode8_result md;
        assert(!cold_train528_ca_hold(&i, ch, 4, &ca));
        assert(!cold_train528_mode8_held(&i, ch, 4, &md));
        assert(ca.selected == 10);
    }
#if defined(DDR528_VENDOR_TRACE) || defined(DDR528_VENDOR_PHYSICAL)
    assert(a == 1068 && b == 49 && pulses == 16 && m.writes - a == 952 && m.mrr - b == 36 &&
           m.pulses - pulses == 12);
#else
    assert(a == 1104 && b == 53 && pulses == 20 && m.writes - a == 968 && m.mrr - b == 40 &&
           m.pulses - pulses == 12);
#endif
    printf("probe writes=%u mrr=%u pulses=%u; combined writes=%u mrr=%u pulses=%u\n", a, b, pulses,
           m.writes - a, m.mrr - b, m.pulses - pulses);
}

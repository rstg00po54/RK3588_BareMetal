#include "post528_finalize.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct pair
{
    uintptr_t a;
    uint32_t v;
};
/* Original continuous trace [7600,7640). */
static const struct pair expected[] = {
    {0xfd586300, 0x2021},     {0xfd587240, 0x2021},     {0xfd586314, 0x20},
    {0xfd586318, 0x40},       {0xfd586304, 0xa00},      {0xfd586308, 0x1400},
    {0xfd58630c, 0x2800},     {0xfd586310, 0},          {0xfd58631c, 0},
    {0xfd587244, 0xa00},      {0xfd587248, 0x1400},     {0xfd58724c, 0x2800},
    {0xfd587250, 0},          {0xfd587254, 0x20},       {0xfd587258, 0x40},
    {0xfd58725c, 0},          {0xfd59e010, 0x1f00000},  {0xfd59800c, 0x1f0000},
    {0xfd800024, 0x20002000}, {0xfd804024, 0x20002000}, {0xfd808024, 0x20002000},
    {0xfd80c024, 0x20002000}, {0xfd7c0850, 0x22012201}, {0xfd7c0854, 0x200020},
    {0xfd7c085c, 0x22012201}, {0xfd7c0860, 0x200020},   {0xfd7c0850, 0x88048804},
    {0xfd7c0854, 0x800080},   {0xfd7c085c, 0x88048804}, {0xfd7c0860, 0x800080},
    {0xfd7c0858, 0x630063},   {0xfd7c0864, 0x630063},   {0xfe0c0018, 0xc5440},
    {0xfd59c01c, 0xf000f},    {0xfe0d0018, 0xc5440},    {0xfd59c04c, 0xf000f},
    {0xfe0e0018, 0xc5440},    {0xfd59d01c, 0xf000f},    {0xfe0f0018, 0xc5440},
    {0xfd59d04c, 0xf000f}};
struct mock
{
    struct pair reg[64];
    unsigned n, nw, np, fail;
    const uint8_t *tags, *param;
};
static void set(struct mock *m, uintptr_t a, uint32_t v)
{
    for (unsigned j = 0; j < m->n; j++)
        if (m->reg[j].a == a)
        {
            m->reg[j].v = v;
            return;
        }
    assert(m->n < 64);
    m->reg[m->n++] = (struct pair){a, v};
}
static uint32_t rd(void *ctx, uintptr_t a)
{
    struct mock *m = ctx;
    for (unsigned j = 0; j < m->n; j++)
        if (m->reg[j].a == a)
            return m->reg[j].v;
    if (a >= 0xf7000000UL && a < 0xfb000000UL)
        switch (a & 0xffffffUL)
        {
            case 0x10000:
                return 0x01080002;
            case 0x10014:
            case 0x10514:
            case 0x20090:
                return 1;
            case 0x30004:
                return 0x3f;
            case 0x3001c:
                return 0x1f1f0707;
            case 0x10008:
                return 0;
            default:
                assert(0);
        }
    return 0;
}
static void wr(void *ctx, uintptr_t a, uint32_t v)
{
    struct mock *m = ctx;
    assert(m->nw < 40 && a == expected[m->nw].a && v == expected[m->nw].v);
    m->nw++;
    if ((a >= 0xfd7c0000UL && a < 0xfd810000UL) || a == 0xfd59e010UL || a == 0xfd59800cUL ||
        (a >= 0xfd59c000UL && a < 0xfd59e000UL))
        v = (rd(ctx, a) & ~(v >> 16)) | (v & (v >> 16));
    set(m, a, v);
}
static int publish(void *ctx, uintptr_t a, const uint8_t *p, size_t n)
{
    struct mock *m = ctx;
    unsigned j = m->np++;
    assert(j < 2);
    if (!j)
        assert(m->nw == 22 && a == 0x1fe000 && n == 780 && p == m->tags);
    else
        assert(m->nw == 40 && a == 0x104000 && n == 320 && p == m->param);
    return m->fail == j + 1 ? -9 : 0;
}
static void seed(struct mock *m, const uint8_t *t, const uint8_t *p)
{
    *m = (struct mock){.tags = t, .param = p};
    set(m, 0xfd7c0858, 0x200);
    set(m, 0xfd7c0864, 0x200);
    for (unsigned ch = 0; ch < 4; ch++)
    {
        set(m, 0xfe0c0018UL + ch * 0x10000UL, 0xc4440);
        set(m, (ch < 2 ? 0xfd59c01cUL : 0xfd59d01cUL) + 0x30 * (ch & 1), 0x10);
    }
}
int main(void)
{
    struct first528_result s = {F528_DONE, 4, 0};
    struct probe528_result p = {
        .first = {F528_DONE, 4, 0}, .stage = P528_DONE, .ch = 4, .candidate_mask = 15};
    const uint32_t geo[] = {1, 10, 3, 1, 1, 0, 16, 0, 0, 0, 16, 0};
    for (unsigned ch = 0; ch < 4; ch++)
    {
        memcpy(p.channel[ch].geometry.g, geo, sizeof geo);
        p.channel[ch].mr.mr8_rank0 = 0x12;
    }
    uint8_t tags[780] = {0}, param[320] = {0};
    struct mock m;
    struct cold_io i = {&m, rd, wr, 0};
    struct post528_finalize_result r;
    seed(&m, tags, param);
    assert(!post528_finalize_reference(&i, &p, &s, 15, publish, &m, tags, param, &r) &&
           r.stage == 6 && m.nw == 40 && m.np == 2);
    for (unsigned j = 1; j <= 2; j++)
    {
        seed(&m, tags, param);
        m.fail = j;
        assert(post528_finalize_reference(&i, &p, &s, 15, publish, &m, tags, param, &r) == -9 &&
               r.stage == (j == 1 ? 3 : 5) && m.nw == (j == 1 ? 22 : 40) && m.np == j);
    }
    seed(&m, tags, param);
    assert(post528_finalize_reference(&i, &p, &s, 7, publish, &m, tags, param, &r) ==
               COLD_BAD_ARG &&
           !m.nw && !m.np);
    puts("finalize: 40 exact MMIO writes, two ordered handoff callbacks, failure stops PASS");
}

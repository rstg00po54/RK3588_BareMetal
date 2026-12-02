#include "second528.h"
#include "post528_50bc.h"
#ifdef DDR528_TRACE_FULL
#include "post528_walk.h"
#include "post528_late.h"
#include "post528_finalize.h"
#include <stdlib.h>
#endif
#include <stdio.h>
#include <inttypes.h>
#include <assert.h>
#ifdef DDR528_VENDOR_TRACE
#define TRACE_EXTRA_WRITES 0U
#else
#define TRACE_EXTRA_WRITES 52U
#endif
struct reg
{
    uintptr_t a;
    uint32_t v;
};
struct mock
{
    struct reg r[2048];
    unsigned n, nw, phase;
    struct probe528_result *probe;
    struct first528_result *second;
#ifdef DDR528_TRACE_FULL
    unsigned model, ch, samples, memops, publishes;
    uint32_t memory[4][16];
#endif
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
    unsigned j = 0;
    while (j < m->n && m->r[j].a != a)
        j++;
    if (j == m->n)
    {
        assert(m->n < 2048);
        m->n++;
    }
    m->r[j] = (struct reg){a, v};
}
static uint32_t rd(void *ctx, uintptr_t a)
{
    struct mock *m = ctx;
    uint32_t v = get(m, a);
#ifdef DDR528_TRACE_FULL
    if (m->phase == 5)
    {
        /* Separate guarded-finalize model: board readback defaults, not raw
         * command words. The original interpreter omits these semantics. */
        if (a >= 0xf7000000UL && a < 0xfb000000UL && (a & 0xffffffUL) == 0x30004)
            return v & 0x3fU;
    }
    if (m->phase == 4 && a >= 0xfe0c0000UL && a < 0xfe100000UL)
    {
        uintptr_t p = 0xfe0c0000UL + m->ch * 0x10000UL;
        unsigned o = (unsigned)(a - p);
        int isA = o >= 0x190 && o <= 0x1e4 && (o - 0x190) % 12 == 0,
            isB = o >= 0x614 && o <= 0x668 && (o - 0x614) % 12 == 0;
        if (isA || isB)
        {
            unsigned first = m->samples++ < 480;
            if (!m->model)
                return 0;
            v = get(m, p + (first ? 0xb48 : 0xb00));
            int k = (v >> 15) & 7, f = (v >> 11) & 7, j = (o - (isA ? 0x190 : 0x614)) / 12;
            unsigned lo =
                         100 + (isA ? 40 - abs(k - (j + 2) % 8) * 3 - abs(f - (j + 3) % 8) * 2 : 0),
                     hi =
                         120 + (isA ? 40 - abs(k - (j + 5) % 8) * 3 - abs(f - (j + 1) % 8) * 2 : 0);
            return lo | (hi << 16);
        }
    }
#endif
    enum first528_stage st = m->phase == 1 && m->probe->stage == P528_FIRST ? m->probe->first.stage
                             : m->phase == 2                                ? m->second->stage
                                                                            : F528_NONE;
    if (a >= 0xf7000000UL && a < 0xfb000000UL)
    {
        unsigned ch = (a - 0xf7000000UL) / 0x1000000UL, o = (a - 0xf7000000UL) % 0x1000000UL;
        uintptr_t c = 0xf7010000UL + ch * 0x1000000UL, p = 0xfe0c0000UL + ch * 0x10000UL;
        if (o == 0x10c84)
            return 1;
        if (o == 0x10080)
            return v & 0x7fffffffU;
        if (o == 0x10090)
            return 0x10000;
        if (o == 0x10514)
            return st == F528_SWITCH ? !(get(m, c + 0x510) & 0x20) : 1;
        if (o == 0x10014)
            return 1;
        if (o == 0x10094)
        {
            unsigned mr = (get(m, c + 0x84) >> 8) & 255, rank = (get(m, c + 0x80) >> 4) & 3,
                     d = (get(m, p + 0xa2c) >> 6) & 31;
            if (mr == 12)
                return rank == 2 ? 0 : d >= 8 && d <= 18 && !(d & 1) ? 0x5c : 0;
            if (mr == 14)
                return 0x5d;
            if (mr == 8)
                return 0x12;
            if (mr == 5)
                return 1;
            return 0;
        }
    }
    if (a >= 0xfe0c0000UL && a < 0xfe100000UL)
    {
        unsigned o = a & 65535;
        if (o == 0xb4)
            return 0x5dfc01ff;
        if (o == 0x3cc)
            return 1;
        if (o == 0xa24 && (v & 1))
            return v | 2;
        if (o >= 0x1f0 && o <= 0x254)
            return o == 0x254 ? 0 : 0x00e000d8;
    }
    if (a >= 0xfd800000UL && a < 0xfd810000UL && (a - 0xfd800000UL) % 0x4000 == 0x18)
        return 0x8000;
    return v;
}
static void wr(void *ctx, uintptr_t a, uint32_t v)
{
    struct mock *m = ctx;
    printf("%08" PRIxPTR " %08" PRIx32 "\n", a, v);
    m->nw++;
#ifdef DDR528_TRACE_FULL
    if (m->phase == 5 && ((a >= 0xfd7c0000UL && a < 0xfd810000UL) || a == 0xfd59e010UL ||
                          a == 0xfd59800cUL || (a >= 0xfd59c000UL && a < 0xfd59e000UL)))
        v = (rd(ctx, a) & ~(v >> 16)) | (v & (v >> 16));
#endif
    set(m, a, v);
}
static void delay(void *ctx, unsigned us)
{
    (void)ctx;
    (void)us;
}
#ifdef DDR528_TRACE_FULL
/* Pure mock temporary-window I/O and handoff events. No physical backend. */
static int memwrite(void *ctx, uint64_t a, uint32_t v)
{
    struct mock *m = ctx;
    assert(a >> 33 < 4 && (a & 0x1ffffffffULL) < 64 && !(a & 3));
    m->memory[a >> 33][(a >> 2) & 15] = v;
    m->memops++;
    return 0;
}
static int memread(void *ctx, uint64_t a, uint32_t *v)
{
    struct mock *m = ctx;
    assert(a >> 33 < 4 && (a & 0x1ffffffffULL) < 64 && !(a & 3));
    *v = m->memory[a >> 33][(a >> 2) & 15];
    m->memops++;
    return 0;
}
static int publish(void *ctx, uintptr_t a, const uint8_t *p, size_t n)
{
    struct mock *m = ctx;
    assert(p);
    unsigned j = m->publishes++;
    assert(j < 2);
    if (!j)
        assert(a == 0x1fe000 && n == 780 && m->nw == 7622 + TRACE_EXTRA_WRITES);
    else
        assert(a == 0x104000 && n == 320 && m->nw == 7640 + TRACE_EXTRA_WRITES);
    return 0;
}
int main(int argc, char **argv)
{
#else
int main(void)
{
#endif
    struct probe528_result p;
    struct first528_result s;
    struct mock m = {.probe = &p, .second = &s};
    struct cold_io i = {&m, rd, wr, delay};
    wr(&m, 0xfd586300, 0);
    wr(&m, 0xfd587240, 0);
    m.phase = 1;
    int rc = cold_probe528(&i, 4, &p);
    fprintf(stderr, "probe rc=%d stage=%u first=%u ch=%u writes=%u\n", rc, p.stage, p.first.stage,
            p.ch, m.nw);
    if (rc)
        return 1;
    m.phase = 2;
    rc = cold_second528(&i, 4, &p, &s);
    fprintf(stderr, "second rc=%d stage=%u ch=%u writes=%u\n", rc, s.stage, s.ch, m.nw);
    if (rc)
        return 1;
    m.phase = 3;
    for (unsigned ch = 0; ch < 4; ch++)
    {
        struct cold_ca_result ca;
        struct cold_mode8_result m8;
        rc = cold_train528_ca_hold(&i, ch, 4, &ca);
        if (!rc)
            rc = cold_train528_mode8_held(&i, ch, 4, &m8);
        fprintf(stderr, "post ch=%u rc=%d writes=%u\n", ch, rc, m.nw);
        if (rc)
            return 1;
        uintptr_t a = 0xfe0c0000UL + ch * 0x10000UL;
        wr(&m, a + 0xafc, (rd(&m, a + 0xafc) & 0xfffff800U) | (rd(&m, a + 0xb4) >> 21));
        wr(&m, a + 0xb4, rd(&m, a + 0xb4) | 0x20000);
        wr(&m, a + 0xb4, rd(&m, a + 0xb4) & ~0x20000U);
    }
    uint8_t mr5;
    extern int cold_mrr_fragment(const struct cold_io *, unsigned, unsigned, unsigned, unsigned,
                                 uint8_t *);
    rc = cold_mrr_fragment(&i, 0, 1, 5, 4, &mr5);
    if (rc)
        return 1;
    struct lp4x_geo geo[4];
    for (unsigned ch = 0; ch < 4; ch++)
        geo[ch] = p.channel[ch].geometry;
    rc = post528_50bc_reference(&i, geo, 4);
    fprintf(stderr, "50bc rc=%d writes=%u\n", rc, m.nw);
    if (rc)
        return 1;
#ifdef DDR528_TRACE_FULL
    struct post528_walk_io wi = {&m, memwrite, memread};
    struct post528_walk_result walk;
    rc = post528_walk_reference(&wi, &walk);
    if (rc)
        return 1;
    assert(m.memops == 256);
    m.phase = 4;
    m.model = argc > 1 && atoi(argv[1]) != 0;
    for (unsigned ch = 0; ch < 4; ch++)
    {
        struct post528_late_result late = {0};
        m.ch = ch;
        m.samples = 0;
        rc = post528_late_channel(&i, ch, 4, &late);
        fprintf(stderr, "late ch=%u rc=%d stage=%u writes=%u samples=%u\n", ch, rc, late.stage,
                m.nw, m.samples);
        if (rc)
            return 1;
        assert(m.samples == 960);
    }
    /* Raw-word mock above follows the original interpreter. For the guarded
  * final phase seed only the documented board CRU/GRF reset/readback state
  * absent from that interpreter; do not turn these into target writes. */
    m.phase = 5;
    set(&m, 0xfd7c0858, 0x200);
    set(&m, 0xfd7c0864, 0x200);
    for (unsigned ch = 0; ch < 4; ch++)
        set(&m, (ch < 2 ? 0xfd59c01cUL : 0xfd59d01cUL) + 0x30 * (ch & 1), 0x10);
    uint8_t tags[780] = {0}, param[320] = {0};
    struct post528_finalize_result f;
    rc = post528_finalize_reference(&i, &p, &s, 15, publish, &m, tags, param, &f);
    fprintf(stderr, "final rc=%d stage=%u writes=%u events=%u\n", rc, f.stage, m.nw, m.publishes);
    if (rc)
        return 1;
    assert(m.nw == 7640 + TRACE_EXTRA_WRITES && m.publishes == 2);
#endif
    return 0;
}

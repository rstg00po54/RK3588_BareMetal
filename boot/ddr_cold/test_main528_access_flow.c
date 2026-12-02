#include "main528_flow.h"
#include "main528_access.h"
#ifdef MAIN528_SRAM
volatile uint32_t main528_dry_status;
static void fail(void)
{
    main528_dry_status = 0x528d00ff;
    for (;;)
        __asm__ volatile("wfe");
}
#define assert(x)                                                                                  \
    do                                                                                             \
    {                                                                                              \
        if (!(x))                                                                                  \
            fail();                                                                                \
    } while (0)
#else
#include <stdio.h>
#include <inttypes.h>
#include <assert.h>
#include <stdlib.h>
#endif
#define DDR528_TRACE_FULL 1
struct reg
{
    uintptr_t a;
    uint32_t v;
};
struct mock
{
    struct main528_access access;
    struct reg r[1024];
    unsigned n, nw, phase;
    struct probe528_result *probe;
    struct first528_result *second;
#ifdef DDR528_TRACE_FULL
    unsigned model, ch, samples, memops, publishes, quiet, gates, failgate;
    uint32_t hash;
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
        assert(m->n < 1024);
        m->n++;
    }
    m->r[j] = (struct reg){a, v};
}
static int iabs(int v)
{
    return v < 0 ? -v : v;
}
static uint32_t rd(void *ctx, uintptr_t a)
{
    struct mock *m = ctx;
    assert(main528_access_allowed(&m->access, a, 0));
    uint32_t v = get(m, a);
#ifdef DDR528_TRACE_FULL
    if (m->phase == 5)
    {
#ifdef DDR528_TEST_POWERDOWN
        if (a >= 0xf7000000UL && a < 0xfb000000UL && (a & 0xffffffUL) == 0x10014)
            return 2;
        if (a >= 0xf7000000UL && a < 0xfb000000UL && (a & 0xffffffUL) == 0x10180)
            return 0x210;
#endif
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
            unsigned lo = 100 +
                          (isA ? 40 - iabs(k - (j + 2) % 8) * 3 - iabs(f - (j + 3) % 8) * 2 : 0),
                     hi = 120 +
                          (isA ? 40 - iabs(k - (j + 5) % 8) * 3 - iabs(f - (j + 1) % 8) * 2 : 0);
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
    assert(main528_access_allowed(&m->access, a, 1));
#ifndef MAIN528_SRAM
    if (!m->quiet)
        printf("%08" PRIxPTR " %08" PRIx32 "\n", a, v);
#endif
    uint32_t x[2] = {(uint32_t)a, v};
    for (unsigned j = 0; j < 2; j++)
        for (unsigned k = 0; k < 4; k++)
            m->hash = (m->hash ^ ((x[j] >> (8 * k)) & 255U)) * 16777619U;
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
/* Pure mock temporary-window I/O and handoff events. No physical backend. */
static int memwrite(void *ctx, uint64_t a, uint32_t v)
{
    struct mock *m = ctx;
    assert(main528_access_walk(&m->access, a));
    m->memory[a >> 33][(a >> 2) & 15] = v;
    m->memops++;
    return 0;
}
static int memread(void *ctx, uint64_t a, uint32_t *v)
{
    struct mock *m = ctx;
    assert(main528_access_walk(&m->access, a));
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
        assert(a == 0x1fe000 && n == 780 && m->nw == 7674);
    else
        assert(a == 0x104000 && n == 320 && m->nw == 7692);
    return 0;
}

static int gate(void *ctx, const struct main528_result *r)
{
    struct mock *m = ctx;
    if (++m->gates == m->failgate)
        return -99;
    assert(!main528_access_enter(&m->access, r->stage, r->ch));
    switch (r->stage)
    {
        case MAIN528_CLEAR:
            m->phase = 0;
            break;
        case MAIN528_PROBE:
            m->phase = 1;
            break;
        case MAIN528_SECOND:
            m->phase = 2;
            break;
        case MAIN528_TRAIN:
        case MAIN528_POST50:
            m->phase = 3;
            break;
        case MAIN528_WALK:
            assert(m->nw == 3756);
            break;
        case MAIN528_LATE:
            m->phase = 4;
            m->ch = r->ch;
            m->samples = 0;
            break;
        case MAIN528_FINAL:
            m->phase = 5;
            set(m, 0xfd7c0858, 0x200);
            set(m, 0xfd7c0864, 0x200);
            for (unsigned ch = 0; ch < 4; ch++)
                set(m, (ch < 2 ? 0xfd59c01cUL : 0xfd59d01cUL) + 0x30 * (ch & 1), 0x10);
            break;
        default:
            assert(0);
    }
    return 0;
}
static struct mock m;
static struct main528_result r;
static const uint8_t tags[780] = {0}, param[320] = {0};
static int run(unsigned model, unsigned quiet, unsigned failgate)
{
    for (size_t j = 0; j < sizeof m; j++)
        ((unsigned char *)&m)[j] = 0;
    m.probe = &r.probe;
    m.second = &r.second;
    m.model = model;
    m.quiet = quiet;
    m.failgate = failgate;
    m.hash = 2166136261U;
    struct main528_platform p = {.mmio = {&m, rd, wr, delay},
                                 .memory = {&m, memwrite, memread},
                                 .gate = gate,
                                 .publish = publish,
                                 .ctx = &m,
                                 .tags = tags,
                                 .param = param};
    int rc = main528_flow(&p, 4, &r);
    if (!rc)
    {
        assert(r.stage == MAIN528_DONE && r.trained_mask == 15 && r.late_mask == 15 &&
               m.nw == 7692 && m.memops == 256 && m.publishes == 2 &&
               m.hash == (model ? 0xe99fb26fU : 0x4441b9bfU));
    }
    return rc;
}
#ifndef MAIN528_SRAM
int main(int argc, char **argv)
{
    if (argc > 1)
    {
        int rc = run((unsigned)atoi(argv[1]), 0, 0);
        assert(!rc);
        fprintf(stderr, "writes %u hash %08x gates %u regs %u\n", m.nw, m.hash, m.gates, m.n);
        return 0;
    }
    for (unsigned j = 0; j < 2; j++)
    {
        assert(!run(j, 1, 0));
        printf("model %u writes %u hash %08x gates %u regs %u\n", j, m.nw, m.hash, m.gates, m.n);
    }
    static const unsigned counts[] = {0,    2,    1878, 2654, 2899, 3144, 3389,
                                      3634, 3756, 3756, 4730, 5704, 6678, 7652};
    unsigned gates = m.gates;
    assert(gates == sizeof counts / sizeof counts[0]);
    for (unsigned j = 1; j <= gates; j++)
    {
        assert(run(0, 1, j) == -99 && r.rc == -99 && m.gates == j && r.stage != MAIN528_DONE &&
               m.nw == counts[j - 1] && !m.publishes);
    }
    printf("%u gate fault injections PASS\n", gates);
    return 0;
}
#else
void boot_main(void)
{
    main528_dry_status = 0x528d0001;
    for (unsigned j = 0; j < 2; j++)
    {
        assert(!run(j, 1, 0));
    }
    main528_dry_status = 0x528d0000;
}
#endif

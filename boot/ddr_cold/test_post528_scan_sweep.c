#include "post528_scan_sweep.h"
#include "post528_scan_boundary.h"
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
    struct reg r[64];
    unsigned n, nw, model, phase, trace;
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
    assert(m->n < 64);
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
    uintptr_t p = 0xfe0c0000UL;
    unsigned o = (unsigned)(a - p);
    int isA = o >= 0x190 && o <= 0x1e4 && (o - 0x190) % 12 == 0,
        isB = o >= 0x614 && o <= 0x668 && (o - 0x614) % 12 == 0;
    if (m->model && (isA || isB))
    {
        uint32_t v = get(m, p + (m->phase == 1 ? 0xb48 : 0xb00));
        int k = (v >> 15) & 7, f = (v >> 11) & 7, j = (o - (isA ? 0x190 : 0x614)) / 12;
        unsigned lo = 100 + (isA ? 40 - abs(k - (j + 2) % 8) * 3 - abs(f - (j + 3) % 8) * 2 : 0),
                 hi = 120 + (isA ? 40 - abs(k - (j + 5) % 8) * 3 - abs(f - (j + 1) % 8) * 2 : 0);
        return lo | (hi << 16);
    }
    return get(m, a);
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
int main(int argc, char **argv)
{
    static const uint32_t expected[5][2] = {{14157315, 7079427},
                                            {32769541, 32769541},
                                            {21497347, 19662341},
                                            {4277405187U, 11798019},
                                            {28837379, 16778757}};
    for (unsigned k = 0; k < 5; k++)
    {
        uint32_t a[8], b[8], r[2];
        for (unsigned j = 0; j < 8; j++)
        {
            a[j] = ((50 + 21 * j + k * 11) << 16) | (100 + 13 * j + k * 7);
            b[j] = ((40 + 20 * j + k * 8) << 16) | (k == 3 ? 200 : 80 + 11 * j);
        }
        r[0] = r[1] = ((k == 1 ? 500U : k == 2 ? 300U : k == 4 ? 256U : 0U) << 16) | 0x0605;
        assert(!post528_scan_first_score(a, b, 3, 6, r) && r[0] == expected[k][0] &&
               r[1] == expected[k][1]);
    }
    static const uint32_t hash[2][3] = {{0x587ecf01, 0x63f7e74d, 0xe7fd134d},
                                        {0xb28cb131, 0x63f7e74d, 0x60823785}};
    static const uint32_t selected[16] = {0x10200, 0x18200, 0x20200, 0x28200, 0x30200, 0x38200,
                                          0xa00,   0x1200,  0x28200, 0x30200, 0x38200, 0x2200,
                                          0x2a00,  0x3200,  0x3a00,  0x20200};
    for (unsigned model = 0; model < 2; model++)
    {
        struct mock m = {.model = model,
                         .phase = 1,
                         .trace = (argc > 1 && atoi(argv[1]) == (int)model),
                         .hash = 2166136261U};
        struct cold_io i = {&m, rd, wr, delay};
        uint32_t a[2], b[16];
        set(&m, 0xfe0c0004, 0x20);
        set(&m, 0xfe0c0008, 0x800000);
        set(&m, 0xfe0c00b0, 0x2ef61);
        set(&m, 0xf7010280, 0x20000000);
        assert(!post528_scan_sweep_first(&i, 0, a));
        printf("model %u first writes %u hash %08x\n", model, m.nw, m.hash);
        assert(m.nw == 292 && m.hash == hash[model][0]);
        assert(get(&m, 0xfe0c0b48) == (model ? 0x18200 : 0x200) &&
               get(&m, 0xfe0c0b4c) == (model ? 0x18200 : 0x200));
        m.nw = 0;
        m.hash = 2166136261U;
        assert(!post528_scan_shell(&i, 0));
        assert(m.nw == 14 && m.hash == hash[model][1]);
        m.nw = 0;
        m.hash = 2166136261U;
        m.phase = 2;
        assert(!post528_scan_sweep_second(&i, 0, b));
        printf("model %u second writes %u hash %08x\n", model, m.nw, m.hash);
        assert(m.nw == 498 && m.hash == hash[model][2]);
        for (unsigned j = 0; j < 16; j++)
            assert(get(&m, 0xfe0c0b00 + 4 * j) == (model ? selected[j] : 0x200));
    }
    puts("first score 5 vectors; both sweeps and intermediate shell: two original trace vectors "
         "PASS");
}

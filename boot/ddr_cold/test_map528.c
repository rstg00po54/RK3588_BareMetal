#include "map528.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct mock
{
    uint32_t primary[8], mirror[8], ram[1024];
    unsigned nw, nr, alias, corrupt;
    uintptr_t fail, order[18];
};
static uint32_t rd(void *ctx, uintptr_t a)
{
    struct mock *m = ctx;
    m->nr++;
    uint32_t v = 0;
    if (a >= 0xfd586300UL && a <= 0xfd58631cUL)
        v = m->primary[(a - 0xfd586300UL) / 4];
    else if (a >= 0xfd587240UL && a <= 0xfd58725cUL)
        v = m->mirror[(a - 0xfd587240UL) / 4];
    else if (a == 0xfd59e010UL || a == 0xfd59800cUL)
        v = 0;
    else if (a >= DDR528_SCRATCH_BASE && a < DDR528_SCRATCH_BASE + DDR528_SCRATCH_SIZE)
    {
        unsigned j = (a - DDR528_SCRATCH_BASE) / 4;
        v = m->ram[m->alias ? j & 511 : j];
        if (m->corrupt)
            v ^= 1;
    }
    else
    {
        assert(a >= 0xf7000000UL && a < 0xfb000000UL);
        switch (a & 0xffffffUL)
        {
            case 0x10000:
                v = 0x01080002;
                break;
            case 0x10014:
            case 0x10514:
                v = 1;
                break;
            case 0x30004:
                v = 0x3f;
                break;
            case 0x3001c:
                v = 0x1f1f0707;
                break;
            default:
                assert(0);
        }
    }
    return a == m->fail ? v ^ 1 : v;
}
static void wr(void *ctx, uintptr_t a, uint32_t v)
{
    struct mock *m = ctx;
    if (m->nw < 18)
        m->order[m->nw] = a;
    m->nw++;
    if (a >= 0xfd586300UL && a <= 0xfd58631cUL)
        m->primary[(a - 0xfd586300UL) / 4] = v;
    else if (a >= 0xfd587240UL && a <= 0xfd58725cUL)
        m->mirror[(a - 0xfd587240UL) / 4] = v;
    else if (a == 0xfd59e010UL)
        assert(v == 0x01f00000);
    else if (a == 0xfd59800cUL)
        assert(v == 0x001f0000);
    else
    {
        assert(a >= DDR528_SCRATCH_BASE && a < DDR528_SCRATCH_BASE + DDR528_SCRATCH_SIZE);
        unsigned j = (a - DDR528_SCRATCH_BASE) / 4;
        m->ram[m->alias ? j & 511 : j] = v;
    }
}
int main(void)
{
    struct mock m = {0};
    struct cold_io io = {&m, rd, wr, 0};
    struct map528_result r;
    struct first528_result s = {F528_DONE, 4, 0};
    struct probe528_result p = {
        .first = {F528_DONE, 4, 0}, .stage = P528_DONE, .ch = 4, .candidate_mask = 15};
    const uint32_t geo[] = {1, 10, 3, 1, 1, 0, 16, 0, 0, 0, 16, 0};
    const uint32_t sys[] = {0x2021, 0xa00, 0x1400, 0x2800, 0, 0x20, 0x40, 0};
    for (unsigned ch = 0; ch < 4; ch++)
    {
        memcpy(p.channel[ch].geometry.g, geo, sizeof geo);
        p.channel[ch].mr.mr8_rank0 = 0x12;
    }
    assert(!map528_publish(&io, &p, &s, 15, &r) && r.step == 7 && m.nw == 18);
    assert(!memcmp(m.primary, sys, sizeof sys) && !memcmp(m.mirror, sys, sizeof sys));
    const uintptr_t order[] = {0xfd586300, 0xfd587240, 0xfd586314, 0xfd586318, 0xfd586304,
                               0xfd586308, 0xfd58630c, 0xfd586310, 0xfd58631c, 0xfd587244,
                               0xfd587248, 0xfd58724c, 0xfd587250, 0xfd587254, 0xfd587258,
                               0xfd58725c, 0xfd59e010, 0xfd59800c};
    assert(!memcmp(m.order, order, sizeof order));
    unsigned n = 0;
    for (unsigned j = 0; j < 16; j++)
    {
        m = (struct mock){.fail = (j < 8 ? 0xfd586300UL : 0xfd587240UL) + 4 * (j & 7)};
        assert(map528_publish(&io, &p, &s, 15, &r) == -8 && r.addr == m.fail);
        n++;
    }
    for (unsigned ch = 0; ch < 4; ch++)
    {
        m = (struct mock){.fail = 0xf7010000UL + ch * 0x1000000UL};
        assert(map528_publish(&io, &p, &s, 15, &r) == -8 && !m.nw);
        n++;
    }
    m = (struct mock){0};
    assert(map528_publish(&io, &p, &s, 7, &r) == COLD_BAD_ARG && !m.nw && !m.nr);
    p.channel[3].mr.mr8_rank0 = 0x10;
    assert(map528_publish(&io, &p, &s, 15, &r) == COLD_BAD_ARG && !m.nw && !m.nr);
    assert(!map528_smoke(&io, &r) && r.step == 5 && m.nw == 3074 && m.nr == 3074);
    m = (struct mock){.alias = 1};
    assert(map528_smoke(&io, &r) == -8 && r.step == 2);
    m = (struct mock){.corrupt = 1};
    assert(map528_smoke(&io, &r) == -8 && r.step == 1 && m.nw == 1);
    printf("map528: 18 ordered writes, %u readback failures, 2 input rejects; 4KiB smoke, alias "
           "and corrupt tests PASS\n",
           n);
}

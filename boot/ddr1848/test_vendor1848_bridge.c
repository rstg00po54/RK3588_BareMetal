#include "vendor1848_bridge.h"
#include <assert.h>
#include <stdio.h>
#define B 0x100000ull
#define H 0x200000ull
#define R 0x300000ull
struct mock
{
    uint32_t header[32], ram[4][16];
    unsigned events, reads, writes, invalid, fail;
};
static uint32_t meta(void *x, uint64_t a)
{
    struct mock *m = x;
    if (a >= B && a < B + 128)
        return m->header[(a - B) / 4];
    if (a == H + 0x100)
        return m->invalid == 1;
    if (a == R + 0x1b0)
        return m->invalid == 2 ? 528 : 1848;
    if (a == R + 0x1b4)
        return m->invalid == 3 ? 7 : 8;
    if (a >= H + 0xd8 && a <= H + 0xe4)
        return m->invalid == 4 ? 15 : (a - H - 0xd8) / 4;
    for (unsigned j = 0; j < 4; j++)
        if (a == R + 108 * j)
            return m->invalid == 5 ? 2 : 1;
    assert(0);
    return 0;
}
static void verify(struct mock *m, uint64_t a, unsigned iswrite, uint32_t val)
{
    unsigned i = m->events++, ch = i / 64, phase = (i % 64) / 32, j = i % 16;
    assert(ch < 4);
    assert(iswrite == (i % 32 < 16));
    assert(a == ((uint64_t)ch << 33) + 4 * j);
    uint32_t want = 1u << j;
    if (phase)
        want = ~want;
    if (iswrite)
        assert(val == want);
}
static void wr(void *x, uint64_t a, uint32_t v)
{
    struct mock *m = x;
    verify(m, a, 1, v);
    m->writes++;
    m->ram[a >> 33][(a & 63) / 4] = v;
}
static uint32_t rd(void *x, uint64_t a)
{
    struct mock *m = x;
    verify(m, a, 0, 0);
    m->reads++;
    uint32_t v = m->ram[a >> 33][(a & 63) / 4];
    return m->fail && a == ((1ull << 33) + 12) ? v ^ 1 : v;
}
int main(void)
{
    struct mock m = {0};
    dfs_prepare_io io = {&m, meta, 0, 0, 0}, dram = {&m, rd, wr, 0, 0};
    m.header[0] = 0x12345678;
    m.header[2] = 0x080d0000;
    m.header[16] = 0x0d680000;
    unsigned g;
    assert(!vendor1848_vref_gates(&io, B, 128, 1848, &g) && g == 3);
    unsigned n = 1;
    for (unsigned k = 0; k < 4; k++)
        for (unsigned f = 0; f < 4; f++)
        {
            unsigned freqs[] = {528, 1065, 1066, 1848};
            m.header[16] = 0x0d080000 | (k << 21);
            assert(!vendor1848_vref_gates(&io, B, 128, freqs[f], &g) && g == (f < 2 ? 0 : k));
            n++;
        }
    assert(vendor1848_vref_gates(&io, B, 64, 1848, &g) == -1 && g == 0);
    m.header[2] = 0x00ff0000;
    assert(vendor1848_vref_gates(&io, B, 128, 1848, &g) == -1);
    m.header[2] = 0x080d0000;
    m.header[0] = 0;
    assert(vendor1848_vref_gates(&io, B, 128, 1848, &g) == -1);
    n += 3;
    printf("PASS %u gate cases (default header, 4 flags x 4 frequencies, 3 invalid)\n", n);
    struct vendor1848_walk_result o;
    for (unsigned k = 1; k <= 5; k++)
    {
        m.invalid = k;
        assert(vendor1848_walk(&io, H, R, &dram, &o) == -1 && !m.events && !o.stage);
    }
    m.invalid = 0;
    for (unsigned fail = 0; fail < 2; fail++)
    {
        m.fail = fail;
        m.events = m.reads = m.writes = 0;
        int rc = vendor1848_walk(&io, H, R, &dram, &o);
        assert(m.events == 256 && o.reads == 128 && o.writes == 128);
        if (fail)
        {
            assert(rc == -2 && o.stage == 1 && o.mismatches == 2 &&
                   o.first_bad == (1ull << 33) + 12 && o.expected == 8 && o.observed == 9 &&
                   o.word == 3 && o.first_channel == 1 && o.first_phase == 0);
        }
        else
        {
            assert(!rc && o.stage == 2 && !o.mismatches);
        }
        printf("walk fail=%u rc=%d writes=%u reads=%u mismatches=%u\n", fail, rc, o.writes, o.reads,
               o.mismatches);
    }
    puts("PASS 7 walk cases, all 512 ordered accesses checked across two complete walks");
}

#include "vendor1848_main.h"
#include <assert.h>
#include <stdio.h>
#define W 0x800000ull
#define H (W + SRAM_H_OFF)
#define B (W + SRAM_R_OFF)
struct mock
{
    unsigned step, fail, bad, reads, writes, dram_r, dram_w;
    uint32_t ram[4][16];
};
/* Integration contract: real gate and walk modules, mocked expensive stages. */
static int event(struct mock *m, unsigned n)
{
    assert(++m->step == n);
    return m->fail == n ? -77 : 0;
}
static uint32_t rd(void *x, uint64_t a)
{
    struct mock *m = x;
    m->reads++;
    if (a == W)
        return 0x12345678;
    if (a == W + 8)
        return 0x080d0000;
    if (a == W + 0x40)
        return m->bad == 1 ? 0x0de80000 : 0x0d680000;
    if (a == H + 0xf8)
        return m->bad == 2;
    if (a == H + 0x100)
        return 0;
    if (a == B + 0x1b0)
        return 1848;
    if (a == B + 0x1b4)
        return 8;
    if (a >= H + 0xd8 && a <= H + 0xe4)
        return (a - H - 0xd8) / 4;
    for (unsigned ch = 0; ch < 4; ch++)
        if (a == B + 108 * ch)
            return 1;
    assert(0);
    return 0;
}
static uint64_t rq(void *x, uint64_t a)
{
    (void)x;
    assert(a == H);
    return 0xf7000000ull;
}
static void wr(void *x, uint64_t a, uint32_t v)
{
    (void)a;
    (void)v;
    struct mock *m = x;
    m->writes++;
    assert(0);
}
static void delay(void *x, uint32_t u)
{
    (void)x;
    (void)u;
    assert(0);
}
static void dw(void *x, uint64_t a, uint32_t v)
{
    struct mock *m = x;
    assert(m->step == 4);
    unsigned ch = a >> 33, j = (a & 63) / 4;
    assert(ch < 4 && a == ((uint64_t)ch << 33) + 4 * j);
    m->dram_w++;
    m->ram[ch][j] = v;
}
static uint32_t dr(void *x, uint64_t a)
{
    struct mock *m = x;
    assert(m->step == 4);
    unsigned ch = a >> 33, j = (a & 63) / 4;
    assert(ch < 4 && a == ((uint64_t)ch << 33) + 4 * j);
    m->dram_r++;
    return m->bad == 3 && ch == 2 && j == 7 ? m->ram[ch][j] ^ 1 : m->ram[ch][j];
}
int vendor1848_prefix(dfs_native *s, uint64_t w, unsigned size, vendor1848_result *out)
{
    assert(w == W && size == SRAM_WORK_SIZE);
    int rc = event(s->base->ctx, 1);
    if (!rc)
    {
        s->header = w;
        out->stage = 5;
    }
    return rc;
}
int dfs_native_call(dfs_native *s, uint32_t f, const uint64_t a[6], uint64_t *v)
{
    assert(f == 0x2dd8 && a[0] == 0xf7000000ull && a[1] == 1 && a[2] == 5 && a[3] == 8);
    int rc = event(s->base->ctx, 2);
    if (!rc)
        *v = 0xff;
    return rc;
}
int vendor1848_50bc(dfs_native *s, uint64_t h, uint64_t r, struct vendor1848_50bc_result *out)
{
    assert(h == H && r == B);
    int rc = event(s->base->ctx, 3);
    if (!rc)
        out->stage = 7;
    return rc;
}
static int approve(void *x, uint64_t h, uint64_t r, const struct vendor1848_50bc_result *o)
{
    assert(h == H && r == B && o->stage == 7);
    return event(x, 4);
}
int vendor1848_late_channel(dfs_native *s, uint64_t h, uint64_t r, unsigned ch, unsigned gates,
                            struct vendor1848_late_result *out)
{
    struct mock *m = s->base->ctx;
    assert(h == H && r == B && ch < 4 && gates == 3 && m->dram_r == 128 && m->dram_w == 128);
    int rc = event(m, 5 + ch);
    if (!rc)
        out->stage = V1848_DONE;
    return rc;
}
int main_map_lp4_native(dfs_native *s, uint64_t h, uint64_t r, main_map_result *out)
{
    assert(h == H && r == B);
    int rc = event(s->base->ctx, 9);
    if (!rc)
    {
        out->stage = 3;
        out->capacity = 0x100000000ull;
    }
    return rc;
}
int main(void)
{
    for (unsigned fail = 0; fail <= 9; fail++)
    {
        struct mock m = {.fail = fail};
        dfs_prepare_io io = {&m, rd, wr, rq, 0}, dram = {&m, dr, dw, 0, 0};
        dfs_native s = {&io, delay, 0, 24000000, 8, 0};
        struct vendor1848_main_result o;
        int rc = vendor1848_main(&s, W, SRAM_WORK_SIZE, &dram, approve, &m, &o);
        if (!fail)
        {
            assert(!rc && o.stage == V1848_MAIN_MAPPED && o.trained == 4 && m.step == 9 &&
                   o.mr5 == 255 && o.map.capacity == 0x100000000ull);
        }
        else
        {
            assert(rc == -77 && o.error == -77 && m.step == fail &&
                   o.trained == (fail < 5 ? 0 : fail - 5));
            if (fail >= 5 && fail <= 8)
                assert(o.stage == V1848_MAIN_LATE && o.ch == fail - 5);
        }
        assert(m.dram_r == (fail && fail <= 4 ? 0 : 128) && m.dram_w == m.dram_r);
    }
    for (unsigned bad = 1; bad <= 3; bad++)
    {
        struct mock m = {.bad = bad};
        dfs_prepare_io io = {&m, rd, wr, rq, 0}, dram = {&m, dr, dw, 0, 0};
        dfs_native s = {&io, delay, 0, 24000000, 8, 0};
        struct vendor1848_main_result o;
        assert(vendor1848_main(&s, W, SRAM_WORK_SIZE, &dram, approve, &m, &o) == -2);
        assert(m.step == (bad == 3 ? 4 : 1) &&
               o.stage == (bad == 3 ? V1848_MAIN_WALK : V1848_MAIN_CONFIG) && !o.trained);
        if (bad == 3)
            assert(o.walk.mismatches == 2 && o.walk.first_channel == 2 && o.walk.word == 7);
        else
            assert(!m.dram_r && !m.dram_w);
    }
    for (unsigned bad = 0; bad < 5; bad++)
    {
        struct mock m = {0};
        dfs_prepare_io io = {&m, rd, wr, rq, 0}, dram = {&m, dr, dw, 0, 0};
        dfs_native s = {&io, delay, 0, 24000000, 8, 0};
        struct vendor1848_main_result o;
        assert(vendor1848_main(&s, bad == 0 ? W + 1 : W,
                               bad == 1 ? SRAM_WORK_SIZE - 1 : SRAM_WORK_SIZE,
                               bad == 2   ? &io
                               : bad == 3 ? 0
                                          : &dram,
                               bad == 4 ? 0 : approve, &m, &o) == -1);
        assert(o.stage == 0 && !m.step && !m.reads && !m.dram_r && !m.dram_w);
    }
    puts("PASS 1 successful composition; 9 injected stage failures; 2 config rejections; 1 "
         "walking-bit failure; 5 input rejections");
}

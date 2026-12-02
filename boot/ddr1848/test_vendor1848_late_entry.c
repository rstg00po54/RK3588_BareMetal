#include "vendor1848_late_entry.h"
#include <assert.h>
#include <stdio.h>
#define H 0x100000ull
#define R 0x102000ull
#define T 0x104000ull
struct mock
{
    uint64_t ctl, phy, g;
    unsigned ch, mode, w, reads, starts, delay, save_writes;
    uint32_t regs[1024], c[0x20000 / 4], grf[1024], scratch[256];
};
static uint32_t rd(void *x, uint64_t a)
{
    struct mock *m = x;
    m->reads++;
    if (a == H + 0xd8 + 4 * m->ch)
        return m->ch;
    if (a == R + 108 * m->ch)
        return m->mode == 2 ? 2 : 1;
    if (a == R + 0x1b0 || a == T)
        return 1848;
    if (a == R + 0x1b4)
        return 8;
    if (a >= R && a < R + 1024)
        return m->scratch[(a - R) / 4];
    if (a >= m->ctl && a < m->ctl + 0x20000)
    {
        unsigned o = a - m->ctl;
        if (o == 0x10014)
            return m->mode == 3 ? 0 : 1;
        return m->c[o / 4];
    }
    if (a >= m->g && a < m->g + 4096)
        return m->grf[(a - m->g) / 4];
    assert(a >= m->phy && a < m->phy + 4096);
    unsigned o = a - m->phy;
    uint32_t v = m->regs[o / 4];
    if (o == 0xa24 && (v & 1))
        return m->mode == 4 && m->starts == 16 ? v & ~2u : v | 2u;
    if (o == 0xe8 && m->mode == 5 && m->starts == 16)
        return 1;
    if (o >= 0x614 && o <= 0x668 && (o - 0x614) % 12 == 0)
        return 0x640064;
    if (o >= 0x190 && o <= 0x1e4 && (o - 0x190) % 12 == 0)
    {
        unsigned c = (m->regs[0xb48 / 4] >> 15) & 7, f = (m->regs[0xb48 / 4] >> 11) & 7;
        return (100 + (c == 5 && !f ? 30 : 10)) | ((100 + (f == 3 && !c ? 40 : 12)) << 16);
    }
    return v;
}
static uint64_t rq(void *x, uint64_t a)
{
    struct mock *m = x;
    if (a == R + 0x230)
        return T;
    if (a == H + 32 * m->ch)
        return m->ctl;
    if (a == H + 32 * m->ch + 8)
        return m->phy;
    if (a == H + (m->ch < 2 ? 0xc8 : 0xd0))
        return m->g;
    assert(0);
    return 0;
}
static void wr(void *x, uint64_t a, uint32_t v)
{
    struct mock *m = x;
    m->w++;
    if (a >= R && a < R + 1024)
    {
        m->scratch[(a - R) / 4] = v;
        m->save_writes++;
        return;
    }
    if (a >= m->g && a < m->g + 4096)
    {
        m->grf[(a - m->g) / 4] = v;
        m->save_writes++;
        return;
    }
    if (a >= m->ctl && a < m->ctl + 0x20000)
    {
        unsigned o = a - m->ctl;
        m->c[o / 4] = v;
        if (o == 0x10180)
            m->save_writes++;
        return;
    }
    assert(a >= m->phy && a < m->phy + 4096);
    unsigned o = a - m->phy;
    assert(m->save_writes == 9);
    if (o == 0xa24 && (v & 1) && !(m->regs[o / 4] & 1))
    {
        assert((v & 0x3020) == 0x1020);
        m->starts++;
    }
    m->regs[o / 4] = v;
}
static void delay(void *x, uint32_t us)
{
    struct mock *m = x;
    assert(us == 1);
    m->delay++;
}
int main(void)
{
    unsigned cases = 0;
    for (unsigned ch = 0; ch < 4; ch++)
        for (unsigned mode = 0; mode < 6; mode++)
        {
            struct mock m = {.ctl = 0xf7000000ull + ch * 0x1000000ull,
                             .phy = 0xfe0c0000ull + ch * 0x10000ull,
                             .g = 0xfd59c000ull + (ch / 2) * 0x1000ull,
                             .ch = ch,
                             .mode = mode};
            m.regs[0xb8 / 4] = 1848;
            m.c[0x10008 / 4] = mode == 1 ? 1 : 0;
            m.c[0x10180 / 4] = 0xa5a5ffffu;
            m.c[0x10280 / 4] = 0x20000000;
            dfs_prepare_io io = {&m, rd, wr, rq, 0};
            dfs_native s = {&io, delay, 0x106000, 24000000, 8, 0};
            struct vendor1848_late_entry_result out;
            int rc = vendor1848_late_entry(&s, H, R, ch, &out);
            if (mode == 1 || mode == 2)
                assert(rc == -1 && !m.w && !out.stage);
            else if (mode == 3)
                assert(rc == -3 && out.stage == 1 && m.w == 2 && !m.starts);
            else
            {
                assert(m.save_writes == 9 && m.starts == 16 && out.group.candidates == 15 &&
                       out.group.score[0] == 241 && out.group.score[1] == 320);
                assert(m.scratch[(32 * ch + 0x238) / 4] == 0xa5a5ffffu &&
                       m.c[0x10180 / 4] == (0xa5a5ffffu & 0xfffbfd00u));
                if (mode == 4 || mode == 5)
                    assert(rc == (mode == 4 ? -2 : -1) && out.stage == 3 && !out.ranks_trained);
                else
                    assert(!rc && out.stage == 4 && out.ranks_trained == 1 && m.delay == 32 &&
                           m.c[0x10280 / 4] == 0x20000000 && !(m.c[0x10208 / 4] & 1));
            }
            printf("ch=%u mode=%u rc=%d stage=%u rank=%u starts=%u writes=%u reads=%u\n", ch, mode,
                   rc, out.stage, out.ranks_trained, m.starts, m.w, m.reads);
            cases++;
        }
    printf("PASS %u late-entry cases\n", cases);
}

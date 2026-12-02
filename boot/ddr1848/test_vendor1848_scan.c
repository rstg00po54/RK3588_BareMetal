#include "vendor1848_scan.h"
#include "vendor1848_voltage.h"
#include <assert.h>
#include <stdio.h>
#define H 0x100000ull
#define R 0x102000ull
#define T 0x104000ull
struct mock
{
    uint64_t ctl, phy;
    unsigned ch, bank, mode, code, mr14, mr15, measure, writes, reads, delays;
    uint32_t regs[1024], c80, c84, c208, c280;
};
static uint32_t rd(void *x, uint64_t a)
{
    struct mock *m = x;
    m->reads++;
    if (a == R + 108 * m->ch)
        return 1;
    if (a == R + 0x1b4)
        return 8;
    if (a == R + 0x1b0 || a == T)
        return 1848;
    if (a == T + 0x44 || a == T + 0x1ec)
        return 3;
    if (a == m->ctl + 0x10008)
        return m->bank;
    if (a == m->ctl + ((uint64_t)m->bank << 20) + 0x50c)
        return 45;
    if (a == m->ctl + 0x10080)
        return m->c80 & 0x7fffffff;
    if (a == m->ctl + 0x10090)
        return 0;
    if (a == m->ctl + 0x10208)
        return m->c208;
    if (a == m->ctl + 0x10280)
        return m->c280;
    if (a >= m->phy && a < m->phy + 4096)
    {
        unsigned o = a - m->phy;
        if (o == 0x684)
            return m->regs[o / 4] | (m->mode == 2 ? 0 : 1);
        if (o == 0x690)
            return 0;
        if (o == 0x69c)
            return m->mode == 1 ? 1023 : 0x10001;
        if (o == 0x6a0)
            return 0x20002;
        return m->regs[o / 4];
    }
    assert(0);
    return 0;
}
static uint64_t rq(void *x, uint64_t a)
{
    struct mock *m = x;
    if (a == H + 32 * m->ch)
        return m->ctl;
    if (a == H + 32 * m->ch + 8)
        return m->phy;
    if (a == R + 0x230)
        return T;
    assert(0);
    return 0;
}
static void wr(void *x, uint64_t a, uint32_t v)
{
    struct mock *m = x;
    m->writes++;
    if (a == m->ctl + 0x10080)
    {
        m->c80 = v;
        return;
    }
    if (a == m->ctl + 0x10084)
    {
        m->c84 = v;
        unsigned mr = v >> 8;
        m->code = v & 255;
        if (mr == 14)
            m->mr14++;
        else
        {
            assert(mr == 15);
            m->mr15++;
        }
        return;
    }
    if (a == m->ctl + 0x10208)
    {
        m->c208 = v;
        return;
    }
    if (a == m->ctl + 0x10280)
    {
        m->c280 = v;
        return;
    }
    if (a >= m->phy && a < m->phy + 4096)
    {
        unsigned o = a - m->phy;
        if (o == 0x684 && (v & 4) && !(m->regs[o / 4] & 4))
            m->measure++;
        m->regs[o / 4] = v;
        return;
    }
    assert(0);
}
static void delay(void *x, uint32_t n)
{
    struct mock *m = x;
    assert(n == 1);
    m->delays++;
}
int main(void)
{
    unsigned reads = 0, writes = 0;
    for (unsigned ch = 0; ch < 4; ch++)
        for (unsigned bank = 0; bank < 4; bank++)
            for (unsigned mode = 0; mode < 3; mode++)
            {
                struct mock m = {.ctl = 0xf7000000ull + ch * 0x1000000ull,
                                 .phy = 0xfe0c0000ull + ch * 0x10000ull,
                                 .ch = ch,
                                 .bank = bank,
                                 .mode = mode};
                dfs_prepare_io io = {&m, rd, wr, rq, 0};
                dfs_native s = {&io, delay, 0x105000, 24000000, 8, 0};
                struct vendor1848_scan_result o;
                int rc = vendor1848_dram_scan(&s, H, R, ch, &o);
                assert(o.original == 420 && o.low == 320 && o.high == 520 && o.count == 21);
                if (mode == 2)
                {
                    assert(rc == -3 && o.stage == 1 && o.measured == 0 && m.mr14 == 1 &&
                           m.mr15 == 1);
                }
                else
                {
                    assert(o.restored == 420 && m.code == 45 && m.mr14 == 22 && m.mr15 == 22 &&
                           m.measure == 21 && o.measured == 21 && m.c208 == 0 && m.c280 == 0);
                    if (mode == 0)
                        assert(!rc && o.stage == 4 && o.best.valid == 21 &&
                               o.best.selected[0] == 490 && o.best.score[0] == 42);
                    else
                        assert(rc == -4 && o.stage == 3 && o.rejected == 21 && o.best.valid == 0);
                }
                reads += m.reads;
                writes += m.writes;
            }
    printf("PASS 48 native scan cases; %u reads %u writes; original voltage restored on completed "
           "scans; timeout stops immediately\n",
           reads, writes);
}

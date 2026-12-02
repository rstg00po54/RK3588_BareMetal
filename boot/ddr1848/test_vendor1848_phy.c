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
    uint32_t regs[1024], c80, c84, c208, c280, shadow, commit;
    unsigned phymeasure, retry_once, phase;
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
        return m->shadow;
    if (a == m->ctl + 0x10c84)
        return m->commit;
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
        if (o == 0x690 || o == 0x68c)
            return 0;
        if (o == 0x69c)
        {
            if (m->phase == 1)
                return 0x10001;
            unsigned code = m->regs[0x3ec / 4] & 63;
            if (m->mode == 1)
                return 1023;
            if (m->mode == 3 && code == 10 && m->retry_once++ == 0)
                return 1023;
            return code >= 10 && code <= 30 ? 0x140014 : 0x10001;
        }
        if (o == 0x6a0)
            return m->phase == 1 ? 0x20002 : 0x160016;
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
    if (a == m->ctl + 0x10c80)
    {
        m->commit = v;
        return;
    }
    if (a == m->ctl + 0x50c)
    {
        m->shadow = v;
        return;
    }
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
        {
            m->measure++;
            m->phase = 1;
        }
        if (o == 0x684 && (v & 2) && !(m->regs[o / 4] & 2))
        {
            m->phymeasure++;
            m->phase = 0;
        }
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
    unsigned n = 0;
    for (unsigned ch = 0; ch < 4; ch++)
        for (unsigned bank = 0; bank < 4; bank++)
            for (unsigned mode = 0; mode < 4; mode++)
            {
                struct mock m = {.ctl = 0xf7000000ull + ch * 0x1000000ull,
                                 .phy = 0xfe0c0000ull + ch * 0x10000ull,
                                 .ch = ch,
                                 .bank = bank,
                                 .mode = mode,
                                 .shadow = 45};
                m.regs[0x3ec / 4] = 12;
                dfs_prepare_io io = {&m, rd, wr, rq, 0};
                dfs_native s = {&io, delay, 0x105000, 24000000, 8, 0};
                struct vendor1848_phy_result p;
                int rc = vendor1848_phy_scan(&s, H, R, ch, &p);
                assert(p.original == 266);
                if (mode == 2)
                {
                    assert(rc == -3 && p.stage == 1 && p.attempted == 1);
                }
                else if (mode == 1)
                {
                    assert(rc == -4 && p.stage == 2 && p.attempted == 64 && p.retries == 64 &&
                           !p.valid && p.restored == 266);
                }
                else
                {
                    assert(!rc && p.stage == 3 && p.attempted == 34 && p.valid == 21 &&
                           p.stopped_early && p.first == 249 && p.last == 421 &&
                           p.selected == 335 && p.restored == 266 && p.retries == (mode == 3));
                    struct vendor1848_scan_result d;
                    assert(!vendor1848_dram_scan(&s, H, R, ch, &d));
                    unsigned before = m.writes;
                    rc = vendor1848_apply_vref(&s, H, R, ch, &p, &d);
                    if (bank)
                        assert(rc == -1 && m.writes == before);
                    else
                    {
                        assert(!rc && m.commit == 1 && m.shadow == 90 && m.code == 90 &&
                               (m.regs[0x3ec / 4] & 63) == 20);
                    }
                }
                n++;
            }
    printf(
        "PASS %u PHY cases, including retry, invalid window, timeout, and bank-zero application\n",
        n);
}

#include "vendor1848_group.h"
#include <assert.h>
#include <stdio.h>
struct mock
{
    uint32_t phy[1024], ctl[0x20000 / 4];
    unsigned n, w, starts, delays, timeout;
};
static uint32_t rd(void *x, unsigned sp, uint32_t o)
{
    struct mock *m = x;
    m->n++;
    assert(!(o & 3));
    if (!sp)
    {
        assert(o < 0x20000);
        return m->ctl[o / 4];
    }
    assert(o < 4096);
    uint32_t v = m->phy[o / 4];
    if (o == 0xa24)
    {
        if (v & 1)
        {
            if (!m->timeout || m->starts < m->timeout)
                v |= 2;
            else
                v &= ~2u;
        }
        return v;
    }
    if (o >= 0x614 && o <= 0x668 && (o - 0x614) % 12 == 0)
        return 0x640064;
    if (o >= 0x190 && o <= 0x1e4 && (o - 0x190) % 12 == 0)
    {
        unsigned c = (m->phy[0xb48 / 4] >> 15) & 7, f = (m->phy[0xb48 / 4] >> 11) & 7;
        return (100 + (c == 5 && !f ? 30 : 10)) | ((100 + (f == 3 && !c ? 40 : 12)) << 16);
    }
    return v;
}
static void wr(void *x, unsigned sp, uint32_t o, uint32_t v)
{
    struct mock *m = x;
    m->n++;
    m->w++;
    assert(!(o & 3));
    if (!sp)
    {
        assert(o < 0x20000);
        m->ctl[o / 4] = v;
        return;
    }
    assert(o < 4096);
    if (o == 0xa24 && (v & 1) && !(m->phy[o / 4] & 1))
        m->starts++;
    m->phy[o / 4] = v;
}
static void delay(void *x, uint32_t us)
{
    struct mock *m = x;
    assert(us == 1);
    m->delays++;
}
int main(void)
{
    for (unsigned mode = 0; mode < 3; mode++)
    {
        struct mock m = {.timeout = mode == 2 ? 6 : 0};
        m.phy[0xb8 / 4] = 1848;
        m.ctl[0x10280 / 4] = mode == 1 ? 0xa0000000 : 0x20000000;
        uint32_t seed = m.ctl[0x10280 / 4];
        struct cold_io io = {&m, rd, wr, delay};
        struct vendor1848_group_result r;
        int rc = vendor1848_group_scan(&io, 8, &r);
        if (mode == 2)
        {
            assert(rc == -2 && r.stage == 2 && r.candidates == 5 && m.starts == 6);
        }
        else
        {
            assert(!rc && r.stage == 4 && r.candidates == 15 && m.starts == 15 && m.delays == 31);
            assert(r.score[0] == 241 && r.score[1] == 320 && r.coarse[0] == 5 && r.fine[1] == 3);
            assert(m.ctl[0x10280 / 4] == seed && !(m.ctl[0x10208 / 4] & 1));
        }
        printf("mode=%u rc=%d stage=%u candidates=%u starts=%u events=%u writes=%u\n", mode, rc,
               r.stage, r.candidates, m.starts, m.n, m.w);
    }
    puts("PASS V36 native dispatcher integration with scripted MMIO");
}

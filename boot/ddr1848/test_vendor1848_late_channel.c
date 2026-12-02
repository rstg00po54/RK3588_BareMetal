/* Integration contract test: stub training modules, real CD78 restore. */
#include "vendor1848_late_channel.h"
#include <assert.h>
#include <stdio.h>
#define H 0x100000ull
#define R 0x102000ull
struct mock
{
    unsigned ch, fail, n, events[8], reads, writes;
    uint64_t a[6];
    uint32_t v[6];
};
static int event(dfs_native *s, unsigned st, unsigned ch)
{
    struct mock *m = s->base->ctx;
    assert(ch == m->ch && m->n < 8);
    m->events[m->n++] = st;
    return m->fail == st ? -99 : 0;
}
int vendor1848_late_entry(dfs_native *s, uint64_t h, uint64_t r, unsigned ch,
                          struct vendor1848_late_entry_result *o)
{
    assert(h == H && r == R);
    int rc = event(s, V1848_ENTRY, ch);
    if (!rc)
        o->stage = 4;
    return rc;
}
int vendor1848_phy_scan(dfs_native *s, uint64_t h, uint64_t r, unsigned ch,
                        struct vendor1848_phy_result *o)
{
    assert(h == H && r == R);
    int rc = event(s, V1848_PHY_SCAN, ch);
    if (!rc)
        o->stage = 3;
    return rc;
}
int vendor1848_dram_scan(dfs_native *s, uint64_t h, uint64_t r, unsigned ch,
                         struct vendor1848_scan_result *o)
{
    assert(h == H && r == R);
    int rc = event(s, V1848_DRAM_SCAN, ch);
    if (!rc)
        o->stage = 4;
    return rc;
}
int vendor1848_apply_vref(dfs_native *s, uint64_t h, uint64_t r, unsigned ch,
                          const struct vendor1848_phy_result *p,
                          const struct vendor1848_scan_result *d)
{
    assert(h == H && r == R && p->stage == 3 && d->stage == 4);
    return event(s, V1848_APPLY, ch);
}
int vendor1848_delay_scan(dfs_native *s, uint64_t h, uint64_t r, unsigned ch,
                          struct vendor1848_delay_result *o)
{
    assert(h == H && r == R);
    int rc = event(s, V1848_DELAY, ch);
    if (!rc)
        o->stage = 5;
    return rc;
}
static uint64_t rq(void *x, uint64_t a)
{
    struct mock *m = x;
    if (a == H + (m->ch < 2 ? 0xc8 : 0xd0))
        return 0xfd59c000ull + (m->ch / 2) * 0x1000;
    if (a == H + 32 * m->ch)
        return 0xf7000000ull + m->ch * 0x1000000ull;
    assert(0);
    return 0;
}
static uint32_t rd(void *x, uint64_t a)
{
    struct mock *m = x;
    m->reads++;
    uint64_t ctl = 0xf7000000ull + m->ch * 0x1000000ull, s = R + 32 * m->ch;
    if (a == R + 0x1b4)
        return 8;
    if (a == ctl + 0x10008)
        return 0;
    if (a == ctl + 8)
        return (16u << 16) | (18u << 24);
    if (a == ctl + 0x580)
        return 16u << 16;
    if (a == s + 0x240)
        return 7;
    if (a == s + 0x248)
        return 0x123;
    if (a == s + 0x24c)
        return 0x4000;
    if (a == s + 0x238)
        return 0x12345678;
    assert(0);
    return 0;
}
static void wr(void *x, uint64_t a, uint32_t v)
{
    struct mock *m = x;
    assert(m->writes < 6);
    m->a[m->writes] = a;
    m->v[m->writes++] = v;
}
static void delay(void *x, uint32_t us)
{
    (void)x;
    (void)us;
    assert(0);
}
static void check_restore(struct mock *m)
{
    unsigned ch = m->ch, f = (ch & 1) * 0x30, o = (0x4c + (ch & 1)) * 4;
    uint64_t g = 0xfd59c000ull + (ch / 2) * 0x1000, s = R + 32 * ch,
             c = 0xf7000000ull + ch * 0x1000000ull;
    assert(m->writes == 6 && m->reads == 9);
    const uint64_t a[6] = {s + 0x244, g + f + 0x18, g + f + 4, g + f + 0x24, g + o, c + 0x10180};
    const uint32_t v[6] = {0, 0xffff0000, 0x1f0007, 0x2fff0123, 0x40004000, 0x12345678};
    for (unsigned j = 0; j < 6; j++)
        assert(m->a[j] == a[j] && m->v[j] == v[j]);
}
int main(void)
{
    unsigned n = 0;
    for (unsigned ch = 0; ch < 4; ch++)
        for (unsigned gates = 0; gates < 5; gates++)
            for (unsigned fail = 0; fail <= V1848_DELAY; fail++)
            {
                struct mock m = {.ch = ch, .fail = fail};
                dfs_prepare_io io = {&m, rd, wr, rq, 0};
                dfs_native s = {&io, delay, 0x105000, 24000000, 8, 0};
                struct vendor1848_late_result o;
                int rc = vendor1848_late_channel(&s, H, R, ch, gates, &o);
                n++;
                if (gates != 0 && gates != 3)
                {
                    assert(rc == -1 && o.stage == 0 && !m.n && !m.writes && !m.reads);
                    continue;
                }
                const unsigned seq[] = {V1848_ENTRY, V1848_PHY_SCAN, V1848_DRAM_SCAN, V1848_APPLY,
                                        V1848_DELAY};
                unsigned i = 0;
                int expected = 0;
                for (unsigned j = 0; j < 5; j++)
                {
                    if (!gates && j >= 1 && j <= 3)
                        continue;
                    assert(m.events[i++] == seq[j]);
                    if (fail == seq[j])
                    {
                        expected = -99;
                        assert(o.stage == fail);
                        break;
                    }
                }
                assert(m.n == i && rc == expected && o.error == expected);
                if (expected)
                    assert(!m.writes && !m.reads);
                else
                {
                    assert(o.stage == V1848_DONE);
                    check_restore(&m);
                }
            }
    printf("PASS %u four-channel gate/phase/failure cases; actual CD78 restore checked\n", n);
    struct vendor1848_late_result o;
    assert(vendor1848_late_channel(0, H, R, 0, 3, &o) == -1 && o.stage == 0);
    puts("PASS null context guard");
}

#include "train528_mode8.h"
#include <assert.h>
#include <stdio.h>
struct mock
{
    uint32_t r[0xe00 / 4], c280, c208, raw[10];
    unsigned period, pulses, writes;
    uintptr_t p, c;
};
static uint32_t rd(void *v, uintptr_t a)
{
    struct mock *m = v;
    if (a == m->c + 0x280)
        return m->c280;
    if (a == m->c + 0x208)
        return m->c208;
    assert(a >= m->p && a < m->p + 0xe00);
    unsigned o = a - m->p;
    if (o == 0xb4)
        return m->period;
    if (o == 0xa24 && (m->r[o / 4] & 1))
        return m->r[o / 4] | 2;
    for (unsigned j = 0; j < 10; j++)
        if (o == 0x1f0 + (j == 9 ? 0x64 : 12 * j))
            return m->raw[j];
    return m->r[o / 4];
}
static void wr(void *v, uintptr_t a, uint32_t x)
{
    struct mock *m = v;
    m->writes++;
    if (a == m->c + 0x280)
    {
        m->c280 = x;
        return;
    }
    if (a == m->c + 0x208)
    {
        m->c208 = x;
        return;
    }
    assert(a >= m->p && a < m->p + 0xe00);
    unsigned o = a - m->p;
    if (o == 0x50 && (x & 0x1000000))
        m->pulses++;
    m->r[o / 4] = x;
}
static void delay(void *v, unsigned us)
{
    (void)v;
    assert(us == 1);
}
static void seed(struct mock *m, unsigned ch)
{
    *m = (struct mock){.p = 0xfe0c0000UL + ch * 0x10000UL,
                       .c = 0xf7010000UL + ch * 0x1000000UL,
                       .period = ch == 3 ? 0x1fa : 0x202};
    m->r[0xb0 / 4] = 1;
    for (unsigned j = 0; j < 9; j++)
        m->raw[j] = ch == 3 ? 0x01cc01c4 : 0x01df01d7;
    m->raw[9] = ch == 3 ? 0x00fc00fc : 0x00ff00ff;
}
int main(void)
{
    struct mock m;
    struct cold_io i = {&m, rd, wr, delay};
    struct cold_mode8_result r;
    for (unsigned ch = 0; ch < 4; ch++)
    {
        seed(&m, ch);
        assert(!cold_train528_mode8(&i, ch, 4, &r));
        assert(r.coarse_lo == 0x1249249 && r.coarse_hi == 0x1249249);
        assert(r.fine[0] == (ch == 3 ? 0x00cf00c7 : 0x00de00d6));
        unsigned w = m.writes;
        seed(&m, ch);
        assert(!cold_train528_mode8_zero_offset(&i, ch, 4, &r) && !r.coarse_lo && !r.coarse_hi &&
               m.writes == w && m.pulses == 3);
        for (unsigned j = 0; j < 10; j++)
            assert(r.fine[j] == m.raw[j]);
        seed(&m, ch);
        m.raw[0] = m.period;
        assert(cold_train528_mode8_zero_offset(&i, ch, 4, &r) == -12 && !m.pulses);
        seed(&m, ch);
        m.period = 0;
        assert(cold_train528_mode8_zero_offset(&i, ch, 4, &r) == -3 && !m.pulses);
    }
    puts("MODE8: 16 native cases PASS (recorded values, no-offset, invalid range, zero period)");
}

#include "post528_phase_mem.h"
#include <assert.h>
#include <stdio.h>
struct mock
{
    uint32_t mem[4][64];
    unsigned temp, alias, shift, fail, ops, writes;
};
static uint32_t *ptr(struct mock *m, uint64_t a)
{
    unsigned w = m->temp ? a >> 33 : 0,
             j = m->temp ? (a & 0x1ffffffffULL) / 4 : (a - 0x02000000) / 4;
    assert(w < 4 && j < (m->temp ? 16 : 64) && !(a & 3));
    return &m->mem[m->alias ? 0 : w][j];
}
static int wr(void *c, uint64_t a, uint32_t v)
{
    struct mock *m = c;
    if (++m->ops == m->fail)
        return -1;
    *ptr(m, a) = v;
    m->writes++;
    return 0;
}
static int rd(void *c, uint64_t a, uint32_t *v)
{
    struct mock *m = c;
    if (++m->ops == m->fail)
        return -1;
    *v = *ptr(m, a);
    if (m->shift)
        *v <<= 16;
    return 0;
}
int main(void)
{
    struct mock m = {.temp = 1};
    struct phase528_io i = {&m, rd, wr};
    struct phase528_result r;
    assert(!phase528_mem_check(&i, 1, 1, 0, &r) && m.ops == 128 && m.writes == 64 &&
           r.windows == 4);
    for (unsigned w = 0; w < 4; w++)
        assert(r.bank[w].count == 16 && !r.bank[w].bad);
    assert(!phase528_mem_check(&i, 1, 0, 0, &r) && m.writes == 64);
    m.shift = 1;
    assert(!phase528_mem_check(&i, 1, 0, 0, &r));
    for (unsigned w = 0; w < 4; w++)
        assert(r.bank[w].bad == 16 && r.bank[w].left16 == 16);
    m = (struct mock){.temp = 1, .alias = 1};
    assert(!phase528_mem_check(&i, 1, 1, 0, &r));
    for (unsigned w = 0; w < 3; w++)
        assert(r.bank[w].bad == 16);
    assert(!r.bank[3].bad);
    m = (struct mock){0};
    assert(!phase528_mem_check(&i, 0, 1, 0, &r) && r.windows == 1 && r.bank[0].count == 64 &&
           !r.bank[0].bad);
    for (unsigned n = 1; n <= 128; n++)
    {
        m = (struct mock){.temp = 1, .fail = n};
        assert(phase528_mem_check(&i, 1, 1, 0, &r) == (n <= 64 ? -2 : -3) && m.ops == n);
    }
    puts("phase memory: temporary/final, retention, shift, cross-window alias, 128 callback faults "
         "PASS");
}

#include "post528_walk.h"
#include <assert.h>
#include <stdio.h>
struct mock
{
    uint32_t mem[4][16];
    unsigned n, fail, alias, corrupt;
};
static void check(struct mock *m, uint64_t a, unsigned is_read, uint32_t *v)
{
    unsigned ch = m->n / 64, phase = (m->n % 64) / 16, j = m->n % 16;
    assert(ch < 4 && a == ((uint64_t)ch << 33) + 4 * j && is_read == (phase & 1));
    *v = UINT32_C(1) << j;
    if (phase >= 2)
        *v = ~*v;
}
static int wr(void *ctx, uint64_t a, uint32_t v)
{
    struct mock *m = ctx;
    uint32_t expect;
    check(m, a, 0, &expect);
    assert(v == expect);
    if (++m->n == m->fail)
        return -1;
    m->mem[a >> 33][((a >> 2) & 15) & (m->alias ? 7 : 15)] = v;
    return 0;
}
static int rd(void *ctx, uint64_t a, uint32_t *v)
{
    struct mock *m = ctx;
    uint32_t expect;
    check(m, a, 1, &expect);
    if (++m->n == m->fail)
        return -1;
    *v = m->mem[a >> 33][((a >> 2) & 15) & (m->alias ? 7 : 15)];
    if (m->corrupt)
        *v ^= 1;
    return 0;
}
int main(void)
{
    struct mock m = {0};
    struct post528_walk_io i = {&m, wr, rd};
    struct post528_walk_result r;
    assert(!post528_walk_reference(&i, &r) && m.n == 256 && r.writes == 128 && r.reads == 128 &&
           r.channel == 4);
    for (unsigned n = 1; n <= 256; n++)
    {
        m = (struct mock){.fail = n};
        assert(post528_walk_reference(&i, &r) == (((n - 1) / 16) & 1 ? -3 : -2) && m.n == n);
    }
    m = (struct mock){.alias = 1};
    assert(post528_walk_reference(&i, &r) == -4 && m.n == 17 && r.channel == 0 && r.phase == 2 &&
           r.address == 0);
    m = (struct mock){.corrupt = 1};
    assert(post528_walk_reference(&i, &r) == -4 && m.n == 17);
    m = (struct mock){0};
    assert(post528_walk_reference(0, &r) == -1 && !m.n);
    puts("walk: 256 ordered operations, 256 callback failures, alias and corruption PASS");
}

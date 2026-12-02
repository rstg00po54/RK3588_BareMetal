#include "post528_dsu_prelude.h"
#include <assert.h>
#include <stdio.h>
struct mock
{
    uint32_t v[4];
    unsigned n, fail, writes;
};
static unsigned idx(uintptr_t a)
{
    assert(a >= 0xfe0100f0UL && a <= 0xfe0100fcUL && !(a & 3));
    return (a - 0xfe0100f0UL) / 4;
}
static int rd(void *ctx, uintptr_t a, uint32_t *v)
{
    struct mock *m = ctx;
    if (++m->n == m->fail)
        return -1;
    *v = m->v[idx(a)];
    return 0;
}
static int wr(void *ctx, uintptr_t a, uint32_t v)
{
    struct mock *m = ctx;
    assert(v == 0 || v == 0xffff);
    m->v[idx(a)] = v;
    m->writes++;
    return ++m->n == m->fail ? -1 : 0;
}
static void seed(struct mock *m)
{
    *m = (struct mock){.v = {0xffff, 0xffff, 0xffff, 0xffff}};
}
static void restored(const struct mock *m)
{
    for (unsigned j = 0; j < 4; j++)
        assert(m->v[j] == 0xffff);
}
int main(void)
{
    struct mock m;
    struct dsu528_io i = {&m, rd, wr};
    struct dsu528_state s = {0};
    seed(&m);
    assert(!dsu528_prelude_begin(&i, &s) && s.pending == 15 && m.writes == 4);
    for (unsigned j = 0; j < 4; j++)
        assert(!m.v[j]);
    assert(!dsu528_prelude_restore(&i, &s) && !s.pending && m.writes == 8);
    restored(&m);
    for (unsigned n = 1; n <= 12; n++)
    {
        seed(&m);
        m.fail = n;
        assert(dsu528_prelude_begin(&i, &s) < 0 && !s.pending);
        restored(&m);
        if (n <= 4)
            assert(!m.writes);
    }
    for (unsigned j = 0; j < 4; j++)
    {
        seed(&m);
        m.v[j] = 0;
        assert(dsu528_prelude_begin(&i, &s) == -1 && !m.writes);
    }
    for (unsigned n = 1; n <= 8; n++)
    {
        seed(&m);
        assert(!dsu528_prelude_begin(&i, &s));
        m.fail = m.n + n;
        assert(dsu528_prelude_restore(&i, &s) == -3 && s.pending);
        m.fail = 0;
        assert(!dsu528_prelude_restore(&i, &s) && !s.pending);
        restored(&m);
    }
    puts("DSU prelude: exact four stores, restore, 12 begin faults, 8 restore faults, unexpected "
         "prestate PASS");
}

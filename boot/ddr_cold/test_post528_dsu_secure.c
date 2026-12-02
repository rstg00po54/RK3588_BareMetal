#include "cold_steps.h"
#include <assert.h>
#include <stdio.h>
int post528_dsu_secure(const struct cold_io *, unsigned, int (*)(void));
struct mock
{
    unsigned n, drop, calls;
    uintptr_t bad;
    uint32_t mst;
    int result;
};
static struct mock *active;
static struct mock fresh(void)
{
    return (struct mock){.mst = 0xffffffffU};
}
static uint32_t rd(void *v, uintptr_t a)
{
    struct mock *m = v;
    uint32_t x;
    if (a == 0xfe010000)
        x = 0xffff0000;
    else if (a >= 0xfe010004 && a <= 0xfe01003c)
        x = 0;
    else if (a == 0xfe010040)
        x = 0xffffffff;
    else if (a == 0xfe010044)
        x = m->mst;
    else
    {
        assert(a >= 0xfe0100f0 && a <= 0xfe0100fc && !(a & 3));
        x = 0xffff;
    }
    return x ^ (m->bad == a ? 1 : 0);
}
static void wr(void *v, uintptr_t a, uint32_t x)
{
    struct mock *m = v;
    assert(a == 0xfe010044 && m->n < 2 && x == (m->n ? 0xffffffffU : 0));
    if (++m->n != m->drop)
        m->mst = x;
}
static int probe(void)
{
    assert(active->mst == 0 && active->n == 1);
    active->calls++;
    return active->result;
}
int main(void)
{
    struct mock m = fresh();
    active = &m;
    struct cold_io i = {&m, rd, wr, 0};
    assert(post528_dsu_secure(&i, 15, probe) == 0 && m.n == 2 && m.calls == 1 &&
           m.mst == 0xffffffffU);
    m = fresh();
    m.result = 1;
    assert(post528_dsu_secure(&i, 15, probe) == 1 && m.n == 2 && m.calls == 1 &&
           m.mst == 0xffffffffU);
    unsigned n = 0;
    for (unsigned j = 0; j < 18; j++)
    {
        m = fresh();
        m.bad = 0xfe010000 + 4 * j;
        assert(post528_dsu_secure(&i, 15, probe) == COLD_BAD_ARG && !m.n && !m.calls);
        n++;
    }
    for (unsigned j = 0; j < 4; j++)
    {
        m = fresh();
        m.bad = 0xfe0100f0 + 4 * j;
        assert(post528_dsu_secure(&i, 15, probe) == COLD_BAD_ARG && !m.n && !m.calls);
        n++;
    }
    m = fresh();
    m.drop = 1;
    assert(post528_dsu_secure(&i, 15, probe) == -8 && m.n == 2 && !m.calls && m.mst == 0xffffffffU);
    m = fresh();
    m.drop = 2;
    assert(post528_dsu_secure(&i, 15, probe) == -9 && m.n == 2 && m.calls == 1 && m.mst == 0);
    m = fresh();
    assert(post528_dsu_secure(&i, 7, probe) == COLD_BAD_ARG && !m.n);
    printf("DSU secure probe: success/abort restoration, %u precondition faults, 2 dropped writes "
           "PASS\n",
           n);
}

#include "ddr528_repeatdiag.h"
#include <assert.h>
#include <stdio.h>
static uint32_t mem[1024];
static unsigned mode, nread, nwrite, groups, bad, stable, variable, reports;
static unsigned ix(uintptr_t a)
{
    assert(a >= DDR528_PATTERN_BASE && a < DDR528_PATTERN_BASE + DDR528_PATTERN_BYTES && !(a & 3));
    return (unsigned)(a - DDR528_PATTERN_BASE) / 4;
}
static int store(uintptr_t a, uint32_t v)
{
    unsigned n = ix(a);
    nwrite++;
    if (mode == 1)
        return 0;
    mem[n] = mode == 3 ? v & ~0x20U : v;
    return 1;
}
static int load(uintptr_t a, uint32_t *v)
{
    unsigned n = ix(a);
    nread++;
    if (mode == 2)
        return 0;
    *v = mem[n];
    if (mode == 4 && (nread & 1))
        *v &= ~0x20U;
    return 1;
}
static void report(const struct repeat528_result *r)
{
    reports++;
    groups += r->groups;
    bad += r->bad;
    stable += r->stable_bad;
    variable += r->variable;
    assert(r->stable_bad + r->variable <= r->groups);
}
int main(void)
{
    for (mode = 0; mode < 5; mode++)
    {
        nread = nwrite = groups = bad = stable = variable = reports = 0;
        int rc = ddr528_repeatdiag(load, store, report);
        assert(rc == (mode == 0 ? 0 : mode == 1 ? -2 : mode == 2 ? -3 : -4));
        if (mode == 1 || mode == 2)
        {
            assert(reports == 1);
            continue;
        }
        assert(nread == 5184 && nwrite == 6720 && groups == 648 && reports == 144);
        if (mode == 0)
            assert(!bad && !stable && !variable);
        if (mode == 3)
            assert(bad && stable && !variable);
        if (mode == 4)
            assert(bad && !stable && variable);
    }
    puts("repeat528: normal, abort, stable corruption, variable reads PASS");
}

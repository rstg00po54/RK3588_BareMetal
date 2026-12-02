#include "ddr528_pattern.h"
#include <assert.h>
#include <stdio.h>
static uint32_t mem[1024];
static unsigned reads, writes, mode;
static unsigned index_of(uintptr_t a)
{
    assert(a >= DDR528_PATTERN_BASE && a < DDR528_PATTERN_BASE + DDR528_PATTERN_BYTES && !(a & 3));
    return (unsigned)(a - DDR528_PATTERN_BASE) / 4;
}
static int store(uintptr_t a, uint32_t v)
{
    unsigned n = index_of(a);
    writes++;
    if (mode == 1)
        return 0;
    if (mode == 3)
        n &= ~1U;
    if (mode != 4)
        mem[n] = v;
    return 1;
}
static int load(uintptr_t a, uint32_t *v)
{
    unsigned n = index_of(a);
    reads++;
    if (mode == 2)
        return 0;
    if (mode == 3)
        n &= ~1U;
    *v = mode == 4 ? 0xffffffffU : mem[n];
    return 1;
}
int main(void)
{
    struct ddr528_pattern_result r;
    assert(!ddr528_pattern(load, store, &r) && r.phase == 8 && reads == 3074 && writes == 3074);
    for (mode = 1; mode <= 4; mode++)
    {
        reads = writes = 0;
        int rc = ddr528_pattern(load, store, &r);
        assert(rc == (mode == 1 ? -2 : mode == 2 ? -3 : -4));
        if (mode == 3)
            assert(r.phase == 3);
        else
            assert(r.phase == 1);
    }
    puts("4KiB patterns: 3074 stores/loads; store abort, load abort, alias, all-ones PASS");
}

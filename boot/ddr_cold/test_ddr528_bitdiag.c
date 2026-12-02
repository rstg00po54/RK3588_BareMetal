#include "ddr528_bitdiag.h"
#include <assert.h>
#include <stdio.h>
static uint32_t mem[1024];
static unsigned mode, reads, writes, reports, errors;
static uint32_t low, high;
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
    *v = mode == 4 ? 0xffffffffU : mode == 5 ? mem[n] & ~0x00400020U : mem[n];
    return 1;
}
static void report(const struct ddr528_bitstats *s)
{
    unsigned bits = 0, words = 0;
    reports++;
    errors += s->errors;
    low |= s->low;
    high |= s->high;
    for (unsigned i = 0; i < 32; i++)
        bits += s->bit[i];
    for (unsigned i = 0; i < 16; i++)
        words += s->word[i];
    assert(words == s->errors && bits >= s->errors);
}
int main(void)
{
    struct ddr528_pattern_result r;
    for (mode = 0; mode <= 5; mode++)
    {
        reads = writes = reports = errors = low = high = 0;
        int rc = ddr528_bitdiag(load, store, report, &r);
        assert(rc == (mode == 0 ? 0 : mode == 1 ? -2 : mode == 2 ? -3 : -4));
        if (mode == 1 || mode == 2)
        {
            assert(reports == 1 && r.phase == 1);
            continue;
        }
        assert(reports == 10 && reads == 7186 && writes == 7186);
        if (mode == 0)
            assert(!errors && r.phase == 20);
        else
            assert(errors && r.phase);
        if (mode == 3)
            assert(r.phase == 3);
        if (mode == 4)
            assert(!low && high == 0xffffffffU);
        if (mode == 5)
            assert(low == 0x00400020U && !high);
    }
    puts("bitdiag: good RAM, store/load abort, alias, constant ones and stuck-low PASS");
}

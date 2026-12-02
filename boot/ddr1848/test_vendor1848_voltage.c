#include "vendor1848_voltage.h"
#include <assert.h>
#include <stdio.h>
static uint32_t hash = 2166136261u;
static void add(uint32_t v)
{
    hash = (hash ^ v) * 16777619u;
}
int main(void)
{
    unsigned n = 0;
    for (unsigned type = 7; type <= 8; type++)
        for (unsigned ch = 0; ch < 4; ch++)
            for (unsigned bank = 0; bank < 4; bank++)
                for (unsigned i = 0; i < 64; i++)
                    for (unsigned dram = 0; dram < 2; dram++)
                    {
                        struct vendor1848_voltage o;
                        int rc = vendor1848_voltage_bounds(type, dram, 0xabcd0000u | i,
                                                           i | ((i & 1) << 6), &o);
                        assert(!rc);
                        add((uint32_t)rc);
                        add(o.min);
                        add(o.max);
                        add(o.current);
                        n++;
                    }
    for (unsigned type = 7; type <= 8; type++)
        for (uint32_t i = 0; i <= 800; i++)
        {
            uint32_t v = i, c;
            assert(!vendor1848_voltage_encode(type, &v, &c));
            add(c);
            add(v);
            n++;
        }
    assert(n == 5698 && hash == 0x7db06fbdu);
    struct vendor1848_voltage o = {1, 2, 3};
    uint32_t v = 123, c = 456;
    assert(vendor1848_voltage_bounds(9, 0, 0, 0, &o) == -1 && o.current == 3);
    assert(vendor1848_voltage_bounds(8, 2, 0, 0, &o) == -1);
    assert(vendor1848_voltage_encode(9, &v, &c) == -1 && v == 123 && c == 456);
    assert(vendor1848_voltage_encode(8, &v, &v) == -1);
    printf("%u vectors, original FNV %08x PASS\n", n, hash);
}

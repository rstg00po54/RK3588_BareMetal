#include "vendor1848_set.h"
#include "vendor1848_voltage.h"
int vendor1848_set_voltage(dfs_native *s, unsigned type, unsigned ch, unsigned rank, unsigned dram,
                           uint32_t value, uint32_t *actual)
{
    if (!s || !s->base || !s->base->read || !s->base->write || !s->base->read64 || !s->delay ||
        !s->header || !s->polls || s->ref_hz != 24000000u || !actual || (type != 7 && type != 8) ||
        ch >= 4 || dram > 1 || (rank != 0 && rank != 1 && rank != 3))
        return -1;
    const dfs_prepare_io *i = s->base;
    uint64_t ret = 0;
    uint64_t ctl = 0xf7000000ull + ch * 0x1000000ull, phy = 0xfe0c0000ull + ch * 0x10000ull;
    if (!dram)
    {
        if (value < 166)
            value = 166;
        if (value > 699)
            value = 699;
        struct vendor1848_voltage v;
        unsigned code;
        for (code = 0; code < 64; code++)
        {
            if (vendor1848_voltage_bounds(type, 0, code, 0, &v))
                return -1;
            if (value <= v.current)
                break;
        }
        if (code >= 64)
            return -1;
        (void)i->read(i->ctx, phy + 0xb8);
        uint32_t old = i->read(i->ctx, phy + 0x3ec);
        i->write(i->ctx, phy + 0x3ec, (old & 0xffffc0c0u) | code | (code << 8));
        uint64_t a[6] = {phy};
        int rc = dfs_native_call(s, 0x16c0, a, &ret);
        if (rc)
            return rc;
        *actual = v.current;
        return 0;
    }
    uint32_t code;
    if (vendor1848_voltage_encode(type, &value, &code))
        return -1;
    uint64_t a[6] = {ctl, rank == 3 ? 3u : 1u << rank, 14, code};
    int rc = dfs_native_call(s, 0x2290, a, &ret);
    if (rc)
        return rc;
    a[2] = 15;
    rc = dfs_native_call(s, 0x2290, a, &ret);
    if (rc)
        return rc;
    *actual = value;
    return 0;
}

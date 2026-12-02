#include "vendor1848_bridge.h"
int vendor1848_vref_gates(const dfs_prepare_io *m, uint64_t h, unsigned bytes, uint32_t freq,
                          unsigned *gates)
{
    if (!gates)
        return -1;
    *gates = 0;
    if (!m || !m->read || !h || (h & 3) || bytes < 12 || h > UINT64_MAX - bytes ||
        m->read(m->ctx, h) != 0x12345678u)
        return -1;
    unsigned ix = (m->read(m->ctx, h + 8) >> 16) & 255u, off = 4 * ix + 12;
    if (off > bytes || bytes - off < 4)
        return -1;
    uint32_t v = m->read(m->ctx, h + off);
    if (freq > 1065)
        *gates = (v >> 21) & 3u;
    return 0;
}
int vendor1848_walk(const dfs_prepare_io *m, uint64_t h, uint64_t r, const dfs_prepare_io *d,
                    struct vendor1848_walk_result *o)
{
    if (!o)
        return -1;
    *o = (struct vendor1848_walk_result){0};
    if (!m || !m->read || !d || !d->read || !d->write || !h || !r || h > UINT64_MAX - 0x100 ||
        r > UINT64_MAX - 0x1b4)
        return -1;
    if (m->read(m->ctx, h + 0x100) || m->read(m->ctx, r + 0x1b0) != 1848 ||
        m->read(m->ctx, r + 0x1b4) != 8)
        return -1;
    for (unsigned ch = 0; ch < 4; ch++)
        if (m->read(m->ctx, h + 0xd8 + 4 * ch) != ch || m->read(m->ctx, r + 108 * ch) != 1)
            return -1;
    o->stage = 1;
    for (unsigned ch = 0; ch < 4; ch++)
        for (unsigned phase = 0; phase < 2; phase++)
        {
            uint64_t base = (uint64_t)ch << 33;
            for (unsigned j = 0; j < 16; j++)
            {
                uint32_t v = 1u << j;
                if (phase)
                    v = ~v;
                d->write(d->ctx, base + 4 * j, v);
                o->writes++;
            }
            for (unsigned j = 0; j < 16; j++)
            {
                uint32_t v = 1u << j;
                if (phase)
                    v = ~v;
                uint64_t a = base + 4 * j;
                uint32_t x = d->read(d->ctx, a);
                o->reads++;
                if (x != v)
                {
                    if (!o->mismatches)
                    {
                        o->first_bad = a;
                        o->first_channel = ch;
                        o->first_phase = phase;
                        o->expected = v;
                        o->observed = x;
                        o->word = j;
                    }
                    o->mismatches++;
                }
            }
        }
    if (o->mismatches)
        return -2;
    o->stage = 2;
    return 0;
}

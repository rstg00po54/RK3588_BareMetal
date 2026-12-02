#include "main_map.h"
#include "map.h"
#define RD(a) s->base->read(s->base->ctx, (a))
#define QD(a) s->base->read64(s->base->ctx, (a))
#define WR(a, v) s->base->write(s->base->ctx, (a), (v))
static uint32_t rdbyte(dfs_native *s, uint64_t a)
{
    return (RD(a & ~3ull) >> ((a & 3u) * 8)) & 255u;
}
/* b4e0..b520, b6f8..b6fc: select table and selector using header fields.
 * Only accept the observed v1.18 LP4/4X layout and known GRF bases. */
static int setup(dfs_native *s, uint64_t h, map_input *m)
{
    if (!s || !s->base || !s->base->read || !s->base->write || !s->base->read64 || !s->header || !h)
        return -1;
    if (RD(s->header) != 0x12345678u || rdbyte(s, s->header + 0xa) != 13 ||
        rdbyte(s, s->header + 0x22) != 60)
        return -1;
    uint64_t sub = s->header + 4 * rdbyte(s, s->header + 0xa),
             table = s->header + 4 * rdbyte(s, s->header + 0x22);
    m->selector = rdbyte(s, sub + 0xa);
    if (m->selector != 2)
        return -1;
    static const uint32_t expected[7] = {0, 0, 0x800, 0x1000, 0x2000, 0, 0x400000};
    for (unsigned i = 0; i < 7; i++)
    {
        m->table[i] = RD(table + 4 * i);
        if (m->table[i] != expected[i])
            return -1;
    }
    m->grf0 = QD(h + 0x98);
    m->grf1 = QD(h + 0xa0);
    m->grf2 = QD(h + 0x90);
    if (m->grf0 != 0xfd586000ull || m->grf1 != 0xfd587000ull || m->grf2 != 0xfd59e000ull)
        return -1;
    for (unsigned i = 0; i < 4; i++)
    {
        m->active[i] = RD(h + 0xd8 + 4 * i);
        if (m->active[i] != i)
            return -1;
    }
    return 0;
}
int main_map_lp4_native(dfs_native *s, uint64_t h, uint64_t r, main_map_result *res)
{
    if (!res)
        return -1;
    *res = (main_map_result){0, 0, 0, 0};
    map_input m = {0};
    if (!r || setup(s, h, &m))
        return res->error = -1;
    m.type = RD(r + 0x1b4);
    if ((m.type != 7 && m.type != 8) || RD(r + 0x1b0) != 1848 || RD(h + 0x100))
        return res->error = -1;
    res->selector = m.selector;
    res->stage = 1;
    uint64_t cap = 0;
    for (unsigned i = 0; i < 4; i++)
    {
        uint32_t *g = m.g[i];
        for (unsigned j = 0; j < 27; j++)
            g[j] = RD(r + 108 * i + 4 * j);
        /* Explicitly reject asymmetric, three-quarter, narrow-die and other
   * geometries outside this tested 4 GiB target. */
        if (g[0] < 1 || g[0] > 2 || g[1] != 10 || g[2] != 3 || g[3] != 1 || g[4] != 1 ||
            g[5] != 0 || g[6] < 14 || g[6] > 18 || g[7] != (g[0] == 2 ? g[6] : 0) ||
            g[14] != (g[0] == 2 ? 4u : 0u))
            return res->error = -2;
        if (i)
            for (unsigned j = 0; j < 15; j++)
                if (g[j] != m.g[0][j])
                    return res->error = -2;
        cap += rank_capacity(g, 15, m.type);
    }
    res->capacity = cap;
    if (cap != 0x100000000ull)
        return res->error = -2;
    res->stage = 2;
    map_io io = {s->base->read, s->base->write, s->base->ctx};
    int rc = channel_map(&io, &m);
    if (rc)
        return res->error = rc;
    /* Original b520 stores the return from bb34. */
    WR(r + 0x1bc, (uint32_t)rc);
    res->stage = 3;
    return 0;
}
int main_cold_mapped_native(dfs_native *s, uint64_t h, uint64_t r, uint64_t p, uint64_t t,
                            unsigned type, main_mapped_result *res)
{
    if (!res)
        return -1;
    *res = (main_mapped_result){0};
    map_input m = {0};
    if (setup(s, h, &m))
        return res->map.error = -1;
    int rc = main_cold_lp4_native(s, h, r, p, t, type, &res->cold);
    if (rc)
        return rc;
    return main_map_lp4_native(s, h, r, &res->map);
}

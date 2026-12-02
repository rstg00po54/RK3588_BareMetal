#include "main_second.h"
#define RD(a) m->read(m->ctx, (a))
#define QD(a) m->read64(m->ctx, (a))
#define WR(a, v) m->write(m->ctx, (a), (v))
#define DO(fn, ...)                                                                                \
    do                                                                                             \
    {                                                                                              \
        const uint64_t args[9] = {__VA_ARGS__};                                                    \
        int rc = io->call(io->ctx, fn, args);                                                      \
        if (rc)                                                                                    \
        {                                                                                          \
            res->helper = fn;                                                                      \
            return res->error = rc;                                                                \
        }                                                                                          \
    } while (0)
int main_second_lp4(const main_second_io *io, uint64_t h, uint64_t r, uint64_t p, uint64_t t,
                    main_second_result *res)
{
    if (!res)
        return -1;
    *res = (main_second_result){0, 15, 0, 0, 0};
    if (!io || !io->mem || !io->call || !io->header || !h || !r || !p || !t)
        return res->error = -1;
    const dfs_prepare_io *m = io->mem;
    if (!m->read || !m->write || !m->read64 || RD(h + 0x100) != 0)
        return res->error = -1;
    uint32_t type = RD(r + 0x1b4);
    if (type != 7 && type != 8)
        return res->error = -1;
    uint64_t ix = io->header + (type == 7 ? 0x18 : 0x20);
    unsigned idx = (RD(ix & ~3ull) >> ((ix & 3u) * 8)) & 255u;
    unsigned freq = RD(io->header + 4 * idx) & 0xfffu;
    res->freq = freq;
    if (freq != 1848)
        return res->error = -1;
    uint32_t active[4];
    unsigned used = 0;
    for (unsigned i = 0; i < 4; i++)
    {
        unsigned ch = active[i] = RD(h + 0xd8 + 4 * i);
        if (ch == 15)
            continue;
        if (ch >= 4 || (used & (1u << ch)) || !QD(h + 32 * ch) || !QD(h + 32 * ch + 8) ||
            RD(r + 108 * ch) < 1 || RD(r + 108 * ch) > 2)
            return res->error = -1;
        used |= 1u << ch;
    }
    if (!(used & 1))
        return res->error = -1;
    res->stage = 1;
    DO(0x6dc4, r, p, t, freq, type, 1);
    if (RD(r + 0x1b0) != freq || RD(r + 0x1b4) != type)
    {
        res->helper = 0x6dc4;
        return res->error = -2;
    }
    res->stage = 2;
    DO(0x89dc, h, r, 1);
    if (RD(h + 0x100) != 0 || RD(r + 0x1b0) != freq || RD(r + 0x1b4) != type)
    {
        res->helper = 0x89dc;
        return res->error = -2;
    }
    for (unsigned i = 0; i < 4; i++)
        if (RD(h + 0xd8 + 4 * i) != active[i])
        {
            res->helper = 0x89dc;
            return res->error = -2;
        }
    /* H+100 optional branch excluded; original skips a8d0..a988 for zero. */
    for (unsigned i = 0; i < 4; i++)
    {
        unsigned ch = active[i];
        if (ch == 15)
            continue;
        res->ch = ch;
        unsigned ranks = RD(r + 108 * ch);
        uint64_t phy = QD(h + 32 * ch + 8);
        if (ranks < 1 || ranks > 2 || !phy || !QD(h + 32 * ch))
        {
            res->helper = 0x89dc;
            return res->error = -2;
        }
        res->stage = 3;
        DO(0x41b8, h, ch, ranks == 2 ? 3 : 0, r, 0, 0, 0x18, 1, 0xff);
        /* 533..1065 MHz PHY pulse path excluded by frequency check. */
        res->stage = 4;
        DO(0x3af4, r, h, ch, ranks, 0, 0);
        res->stage = 5;
        uint32_t v = RD(phy + 0xb4) >> 21;
        WR(r + 0x2b8 + 4 * ch, v);
        WR(phy + 0xafc, (RD(phy + 0xafc) & 0xfffff800u) | v);
        WR(phy + 0xb4, RD(phy + 0xb4) | 0x20000u);
        WR(phy + 0xb4, RD(phy + 0xb4) & ~0x20000u);
        DO(0x6da4, h, ch, r);
    }
    res->stage = 6;
    res->ch = 15;
    return 0;
}

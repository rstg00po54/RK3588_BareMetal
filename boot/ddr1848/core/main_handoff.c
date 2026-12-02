#include "main_handoff.h"
#define RD(a) s->base->read(s->base->ctx, (a))
#define QD(a) s->base->read64(s->base->ctx, (a))
#define WR(a, v) s->base->write(s->base->ctx, (a), (v))
int main_final_registers(dfs_native *s, uint64_t h)
{
    if (!s || !s->base || !s->base->read || !s->base->read64 || !s->base->write || !h)
        return -1;
    uint64_t cru = QD(h + 0x88);
    if (cru != 0xfd7c0000ull)
        return -1;
    if (QD(h + 0xc8) != 0xfd59c000ull || QD(h + 0xd0) != 0xfd59d000ull)
        return -1;
    unsigned used = 0;
    for (unsigned i = 0; i < 4; i++)
    {
        unsigned ch = RD(h + 0xd8 + 4 * i);
        if (ch == 15)
            continue;
        if (ch > 3 || (used & (1u << ch)) || QD(h + 32 * ch + 8) != 0xfe0c0000ull + ch * 0x10000ull)
            return -1;
        used |= 1u << ch;
    }
    if (!used)
        return -1;
    WR(cru + 0x850, 0x22012201);
    WR(cru + 0x854, 0x00200020);
    WR(cru + 0x85c, 0x22012201);
    WR(cru + 0x860, 0x00200020);
    WR(cru + 0x850, 0x88048804);
    WR(cru + 0x854, 0x00800080);
    WR(cru + 0x85c, 0x88048804);
    WR(cru + 0x860, 0x00800080);
    WR(cru + 0x858, 0x00630063);
    WR(cru + 0x864, 0x00630063);
    for (unsigned i = 0; i < 4; i++)
    {
        unsigned ch = RD(h + 0xd8 + 4 * i);
        if (ch == 15)
            continue;
        uint64_t phy = QD(h + 32 * ch + 8);
        WR(phy + 0x18, RD(phy + 0x18) | 0x1000u);
        WR(QD(h + (ch > 1 ? 0xd0 : 0xc8)) + 0x1c + 0x30 * (ch & 1u), 0x000f000f);
    }
    return 0;
}
int main_handoff_record(const uint8_t *header, unsigned len, unsigned type, uint64_t reserved,
                        uint8_t *out, unsigned outlen)
{
    if (!header || !out || len != 0x130 || outlen < 0x140 || (type != 7 && type != 8))
        return -1;
    if (header[0] != 0x78 || header[1] != 0x56 || header[2] != 0x34 || header[3] != 0x12)
        return -1;
    /* Non-overlapping caller buffers required. Explicit little endian. */
    for (unsigned i = 0; i < 4; i++)
    {
        out[i] = (uint8_t)(len >> (8 * i));
        out[4 + i] = (uint8_t)(type >> (8 * i));
    }
    for (unsigned i = 0; i < 8; i++)
        out[8 + i] = (uint8_t)(reserved >> (8 * i));
    for (unsigned i = 0; i < len; i++)
        out[16 + i] = header[i];
    return 0;
}
static void put_le(uint8_t *out, uint64_t v, unsigned n)
{
    for (unsigned i = 0; i < n; i++)
        out[i] = (uint8_t)(v >> (8 * i));
}
int main_uart_record(uint32_t config, uint8_t *out, unsigned outlen)
{
    if (!out || outlen < 40)
        return -1;
    for (unsigned i = 0; i < 40; i++)
        out[i] = 0;
    unsigned port = config >> 28;
    if (port > 9)
        return 0;
    put_le(out + 4, 1, 4);
    put_le(out + 8, port ? 0xfeb40000ull + (port - 1) * 0x10000ull : 0xfd890000ull, 8);
    put_le(out + 16, config & 0xffffffu, 4);
    put_le(out + 20, (config >> 24) & 15u, 4);
    put_le(out + 24, port, 4);
    return 0;
}
static void wr64(dfs_native *s, uint64_t a, uint64_t v)
{
    WR(a, (uint32_t)v);
    WR(a + 4, (uint32_t)(v >> 32));
}
int main_platform_descriptor(dfs_native *s, uint64_t h)
{
    if (!s || !s->base || !s->base->write || !h || (h & 7))
        return -1;
    for (unsigned i = 0; i < 4; i++)
        wr64(s, h + 32 * i, 0xf7000000ull + 0x1000000ull * i);
    for (unsigned i = 0; i < 4; i++)
        wr64(s, h + 32 * i + 8, 0xfe0c0000ull + 0x10000ull * i);
    for (unsigned i = 0; i < 4; i++)
        wr64(s, h + 32 * i + 16, 0xfd800000ull + 0x4000ull * i);
    for (unsigned i = 0; i < 4; i++)
        wr64(s, h + 32 * i + 24, 0xfe000000ull + 0x2000ull * i);
    wr64(s, h + 0xc8, 0xfd59c000);
    wr64(s, h + 0xd0, 0xfd59d000);
    wr64(s, h + 0x98, 0xfd586000);
    wr64(s, h + 0xa0, 0xfd587000);
    wr64(s, h + 0x88, 0xfd7c0000);
    wr64(s, h + 0xb8, 0xfd8d0000);
    wr64(s, h + 0xc0, 0xfd588000);
    wr64(s, h + 0x80, 0xfd58a000);
    wr64(s, h + 0x90, 0xfd59e000);
    return 0;
}
static int poll_any(dfs_native *s, uint64_t a, uint32_t mask, int nonzero)
{
    for (unsigned i = 0; i < s->polls; i++)
        if (!!(RD(a) & mask) == nonzero)
            return 0;
    return -2;
}
int main_platform_handshake(dfs_native *s, uint64_t h)
{
    if (!s || !s->base || !s->base->read || !s->base->read64 || !s->base->write || !s->polls || !h)
        return -1;
    if (QD(h + 0xb8) != 0xfd8d0000ull)
        return -1;
    uint64_t b = 0xfd8d8000ull;
    WR(b + 0x110, 0xf000f000);
    if (poll_any(s, b + 0x118, 0xf0000000, 1) || poll_any(s, b + 0x120, 0xf0000000, 1))
        return -2;
    WR(b + 0x160, 0x30003);
    WR(b + 0x154, 0x30003);
    if (poll_any(s, b + 0x184, 3, 1))
        return -2;
    WR(b + 0x154, 0x30000);
    if (poll_any(s, b + 0x184, 3, 0))
        return -2;
    WR(b + 0x160, 0x30000);
    WR(b + 0x110, 0xf0000000);
    return 0;
}

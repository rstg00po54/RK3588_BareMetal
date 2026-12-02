#include "ddr_record.h"
#include "map.h"
#define R(a) s->base->read(s->base->ctx, (a))
#define Q(a) s->base->read64(s->base->ctx, (a))
#define W(a, v) s->base->write(s->base->ctx, (a), (v))
static void le64(uint8_t *b, unsigned off, uint64_t v)
{
    for (unsigned i = 0; i < 8; i++)
        b[off + i] = (uint8_t)(v >> (8 * i));
}
int main_ddr_record_4g(dfs_native *s, uint64_t h, uint64_t r, unsigned flag, uint8_t *out,
                       unsigned size)
{
    if (!s || !s->base || !s->base->read || !s->base->read64 || !s->base->write || !h || !r ||
        !out || size < DDR_RECORD_SIZE || flag > 1)
        return -1;
    if (Q(h + 0x98) != 0xfd586000ull)
        return -1;
    uint32_t type = R(r + 0x1b4), rank = R(r), dual = rank == 2;
    if ((type != 7 && type != 8) || (rank != 1 && rank != 2))
        return -1;
    uint64_t aux[4];
    for (unsigned ch = 0; ch < 4; ch++)
    {
        uint32_t g[27];
        for (unsigned i = 0; i < 27; i++)
            g[i] = R(r + 108 * ch + 4 * i);
        aux[ch] = Q(h + 32 * ch + 24);
        if (R(h + 0xd8 + 4 * ch) != ch || aux[ch] != 0xfe000000ull + ch * 0x2000ull ||
            g[0] != rank || g[1] != 10 || g[2] != 3 || g[3] != 1 || g[4] != 1 || g[5] != 0 ||
            g[6] != (dual ? 15u : 16u) || g[7] != (dual ? 15u : 0u) || g[14] != (dual ? 4u : 0u) ||
            rank_capacity(g, 15, type) != 0x40000000ull)
            return -1;
    }
    uint32_t v0 = R(0xfd586300), v1 = R(0xfd586300);
    uint32_t expected = dual ? 0x2421 : 0x2021;
    if (v0 != expected || v1 != expected)
        return -2;
    for (unsigned i = 0; i < DDR_RECORD_SIZE; i++)
        out[i] = 0;
    le64(out, 0, flag ? 2 : 1);
    if (flag)
    {
        if (dual)
            for (unsigned ch = 0; ch < 4; ch++)
                W(aux[ch] + 0xc, 0x1010);
        le64(out, 0x10, 0x1f0000000ull);
        le64(out, 0x18, 0xf0000000ull);
        le64(out, 0x20, 0x10000000ull);
    }
    else
        le64(out, 0x10, 0xf0000000ull);
    le64(out, 0xa8, 2);
    return 0;
}

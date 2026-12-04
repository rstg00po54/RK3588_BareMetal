#include "vendor1848_cb78.h"
#if __has_include("internal.h")
#include "internal.h"
#else
#include "dfs_post.h"
#endif
#define R(a) io->read(io->ctx, (a))
#define Q(a) io->read64(io->ctx, (a))
#define W(a, v) io->write(io->ctx, (a), (v))
int vendor1848_cb78(const dfs_prepare_io *io, uint64_t h, unsigned ch, uint64_t r) {
    if (!io || !io->read || !io->read64 || !io->write || !h || !r || ch >= 4)
        return -1;
    unsigned type = R(r + 0x1b4);
    if (type != 7 && type != 8)
        return -1;
    uint64_t ctl = Q(h + 32 * ch), g0 = Q(h + 0xc8), g1 = Q(h + 0xd0), phy = Q(h + 32 * ch + 8);
    uint64_t g = ch > 1 ? g1 : g0, c = ctl + 0x10000;
    if (ctl != 0xf7000000ull + ch * 0x1000000ull || phy != 0xfe0c0000ull + ch * 0x10000ull ||
        g != 0xfd59c000ull + (ch / 2) * 0x1000ull)
        return -1;
    unsigned rank = R(r + 108 * ch);
    if (rank != 1 && rank != 2)
        return -1;
    uint32_t timing;
    int rc = dfs_post_timing(io, h, ch, r, &timing);
    if (rc)
        return rc;
    unsigned f = (ch & 1) * 0x30, o = (0x4c + (ch & 1)) * 4;
    W(g + f + 0x18, timing | 0xffff0000u);
    W(g + f + 4, 0x1f0017u);
    W(g + f + 0x24, (R(c + 0x100) & 1) ? 0x2fff2fffu : 0x2fff2000u);
    W(g + o, 0x40004000u);
    W(phy + 0xe04, R(phy + 0xe04) | 0x80000000u);
    if (Q(h + 0xe8))
        W(c + 0x180, R(c + 0x180) | 0x200u);
    unsigned mask = R(r + 108 * ch) == 2 ? 3 : 1;
    unsigned ec = R(h + 0xec);
    W(c + 0x180, (R(c + 0x180) & 0xffffff0fu) | (ec ? mask << 4 : 0));
    unsigned e8 = R(h + 0xe8);
    W(c + 0x180, (R(c + 0x180) & 0xfffffff0u) | (e8 ? mask : 0));
    return 0;
}
#undef R
#undef Q
#undef W

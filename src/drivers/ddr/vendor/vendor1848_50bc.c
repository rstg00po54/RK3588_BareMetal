#include "vendor1848_50bc.h"
#include "vendor1848_tempmap.h"
#include "vendor1848_cb78.h"
#if __has_include("internal.h")
#include "internal.h"
#else
#include "map.h"
#endif
#define R(a) io->read(io->ctx, (a))
#define Q(a) io->read64(io->ctx, (a))
#define W(a, v) io->write(io->ctx, (a), (v))
int vendor1848_50bc(dfs_native *s, uint64_t h, uint64_t r, struct vendor1848_50bc_result *out) {
    if (!out)
        return -1;
    *out = (struct vendor1848_50bc_result){0};
    if (!s || !s->base || !s->base->read || !s->base->write || !s->base->read64 || !s->delay ||
        !s->header || s->ref_hz != 24000000 || !s->polls || !h || !r)
        return out->error = -1;
    const dfs_prepare_io *io = s->base;
    uint32_t g[4][27], c[3], pair[2][2] = {{0}};
    uint64_t ctl[4], aux[4];
    for (unsigned j = 0; j < 3; j++)
        c[j] = R(r + 0x1b0 + 4 * j);
    if (c[0] != 1848 || c[1] != 8 || c[2] != 4 || R(h + 0x100) || Q(h + 0x80) != 0xfd58a000ull ||
        Q(h + 0xc0) != 0xfd588000ull || Q(h + 0xc8) != 0xfd59c000ull ||
        Q(h + 0xd0) != 0xfd59d000ull)
        return out->error = -1;
    uint64_t p = Q(r + 0x228), t = Q(r + 0x230);
    if (!p || !t || R(t) != 1848)
        return out->error = -1;
    for (unsigned ch = 0; ch < 4; ch++) {
        ctl[ch] = Q(h + 32 * ch);
        aux[ch] = Q(h + 32 * ch + 24);
        if (R(h + 0xd8 + 4 * ch) != ch || ctl[ch] != 0xf7000000ull + ch * 0x1000000ull ||
            aux[ch] != 0xfe000000ull + ch * 0x2000ull ||
            Q(h + 32 * ch + 8) != 0xfe0c0000ull + ch * 0x10000ull || (R(ctl[ch] + 0x10008) & 3))
            return out->error = -1;
        for (unsigned j = 0; j < 27; j++)
            g[ch][j] = R(r + 108 * ch + 4 * j);
        uint32_t *q = g[ch];
        if (q[0] != 1 || q[1] != 10 || q[2] != 3 || q[3] != 1 || q[4] != 1 || q[5] || q[6] != 16 ||
            q[7] || q[14] || rank_capacity(q, 0, 8) != 0x40000000ull)
            return out->error = -1;
    }
    out->stage = 1;
    out->type_rank = 8u << 27;
    for (unsigned ch = 0; ch < 4; ch++) {
        out->ch = ch;
        out->helper = 0x2dd8;
        uint64_t a[6] = {ctl[ch], 1, 8}, v = 0;
        int rc = dfs_native_call(s, 0x2dd8, a, &v);
        if (rc)
            return out->error = rc;
        out->type_rank |= g[ch][4] << (12 + ch);
        out->mr8 |= (uint32_t)(v & 255u) << (8 * ch);
    }
    out->stage = 2;
    out->helper = 0;
    W(0xfd588088ull, out->type_rank);
    W(0xfd58808cull, out->mr8);
    for (unsigned ch = 0; ch < 4; ch++) {
        out->ch = ch;
        out->stage = 3;
        out->helper = 0;
        W(aux[ch] + 8, g[ch][14]);
        if (vendor1848_pack1174(g[ch], c, ch, pair[ch / 2]))
            return out->error = -1;
        if (ch < 2) {
            W(0xfd58a208ull, pair[0][0]);
            W(0xfd58a20cull, pair[0][1]);
            W(0xfd58a210ull, 0);
            W(0xfd58a214ull, 0);
        } else {
            W(0xfd58a210ull, pair[1][0]);
            W(0xfd58a214ull, pair[1][1]);
        }
        /* Original 5240..5254 forces a 4 GiB temporary aperture for this rank. */
        W(aux[ch] + 0xc, 0x40);
        uint64_t a[6] = {h, ch, r}, v = 0;
        out->stage = 4;
        out->helper = 0xc6ec;
        int rc = dfs_native_call(s, 0xc6ec, a, &v);
        if (rc)
            return out->error = rc;
        uint64_t b[6] = {ctl[ch], 0, r + 108 * ch, 8, 1848};
        out->stage = 5;
        out->helper = 0x2748;
        rc = dfs_native_call(s, 0x2748, b, &v);
        if (rc)
            return out->error = rc;
        if (R(h + 0xf0))
            W(ctl[ch] + 0x10100, R(ctl[ch] + 0x10100) | 1u);
        out->stage = 6;
        out->helper = 0xcb78;
        rc = vendor1848_cb78(io, h, ch, r);
        if (rc)
            return out->error = rc;
    }
    out->stage = 7;
    out->helper = 0;
    return 0;
}
#undef R
#undef Q
#undef W

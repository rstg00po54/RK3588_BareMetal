#include "internal.h"

/* controller */
/* 53e4..5e34, types 7/8 only, independently structured C. Offset-based write trace. */

#define P(o) p[(o) / 4]
#define T(o) t[(o) / 4]
#define W(o, v)                                                                                    \
    do {                                                                                           \
        out[n++] = (struct ctl_write){(bank << 20) + (o), (v)};                                    \
    } while (0)
static uint32_t mx(uint32_t a, uint32_t b) {
    return a > b ? a : b;
}
int ctl_pack_lp4(const uint32_t *p, uint32_t *t, uint32_t h_f0, uint32_t h_f4, uint32_t bank,
                 const uint8_t *row, uint32_t initial_5a4, struct ctl_write *out) {
    if (!p || !t || !row || !out || bank > 3 || (P(0x28) != 7 && P(0x28) != 8))
        return -1;
    int n = 0;
    uint32_t f = T(0), hl = T(0x1f0) / 2, wl = T(0x1ec), rl = T(0x1e8);
    W(0, ((wl + T(0x30) + hl + 1) << 24) | ((T(0x54) >> 10) << 8) | T(0x58) | (T(0x5c) << 16));
    W(0x18, T(0x78) + 2);
    W(0x600, h_f4 ? (0x82100000u | (T(0x20) >> 3)) : (0x02100000u | ((T(0x20) + 31) >> 5)));
    W(0x604, T(0x60));
    W(0xb80, 0x20000);
    W(0x588, (wl - 2) | 0x200);
    W(0x5a4, (initial_5a4 & 0xffffe0e0u) | 0x801);
    W(0x5a8, 0x00500003);
    if (h_f0) {
        uint32_t q = (f + 999 + (7 * f) / 8) / 1000;
        W(0xb04,
          ((q + T(0x24)) << 24) | ((q + T(0x58)) << 16) | ((q + T(0x2c)) << 8) | (q + T(0x44)));
        W(0xb08, (3 * f + 999 + (3 * f) / 4) / 1000 + T(0x3c));
        W(0xb00, f * 0x28c58u);
    }
    W(0xd04, 0x808);
    uint32_t k = (7 * P(0x2c) + P(0x2c) / 2 + 999) / 1000;
    W(4, (mx(k, mx(T(0x78), 3)) << 16) | (T(0x38) << 8) | T(0x40));
    uint32_t z = mx((uint32_t)row[13] + 4, T(0x6c));
    uint32_t v = P(0x40) ? hl - T(0xa8) + rl + 2 + z - T(0xc8) : hl - wl + rl + 3 + z;
    uint32_t u = hl + 1 + wl + T(0x4c);
    W(8, (wl << 24) | (rl << 16) | (v << 8) | u);
    W(0xd08, ((v + 8) << 8) | (hl + 9 + wl + T(0x4c)));
    k = mx((7 * f + f / 2 + 999) / 1000, 8);
    W(0xc,
      (T(0x9c) << 16) | ((rl + T(0x6c) + T(0x38) - 8 + hl + k) << 8) | (wl + T(0x30) + hl + 1 + k));
    W(0x10, ((T(0x24) - T(0x1e4)) << 24) | (T(0x48) << 16) | (T(0x44) << 8) | T(0x28));
    W(0x14, (mx(T(0x1c0), 8) << 24) | (T(0x1c4) << 16) | (mx(T(0x17c), T(0x84)) << 8) | T(0x84));
    W(0x30, mx(T(0x178), T(0x180)) << 16);
    W(0x34, (T(0xac) << 24) | (T(0x16c) << 16) | T(0x174));
    W(0x38, (mx((40 * f + 999) / 1000, 8) << 16) | T(0x70));
    W(0x64, 0x40000 | ((hl + 1 + wl + T(0x30)) << 8) | T(0x38));
    W(0x608, T(0x170) << 16);
    T(0x134) = (T(0x134) & ~8u) | ((uint32_t)row[9] << 3);
    W(0x500, (T(0x134) << 16) | T(0x138));
    W(0x504, (T(0x13c) << 16) | T(0x154));
    W(0x508, (T(0x14c) << 16) | T(0x150));
    W(0x50c, (T(0x168) << 16) | T(0x158));
    W(0x580, 0x07000200 | ((rl + 15) << 16) | (wl - 2));
    W(0x800, (T(0x19c) << 16) | T(0x198));
    return n;
}
#undef P
#undef T
#undef W

/* dfs_post */
#define R(a) io->read(io->ctx, (a))
#define W(a, v) io->write(io->ctx, (a), (v))
#define Q(a) io->read64(io->ctx, (a))
static int valid(const dfs_prepare_io *io, uint64_t h, unsigned ch, uint64_t r) {
    return io && io->read && io->write && io->read64 && h && r && ch < 4;
}
int dfs_state_save(const dfs_prepare_io *io, uint64_t h, unsigned ch, uint64_t r, unsigned polls) {
    if (!valid(io, h, ch, r) || !polls)
        return -2;
    uint64_t g = Q(h + (ch < 2 ? 0xc8 : 0xd0)), c = Q(h + 32 * ch) + 0x10000, s = r + 32 * ch;
    unsigned f = (ch & 1) * 0x30, o = (0x4c + (ch & 1)) * 4;
    W(s + 0x238, R(c + 0x180));
    W(c + 0x180, R(c + 0x180) & 0xfffbfd00u);
    while ((R(c + 0x14) & 7) != 1) {
        if (!--polls)
            return -3;
    }
    W(s + 0x244, R(g + f + 0x18) & 0xffffu);
    W(s + 0x240, R(g + f + 4) & 31u);
    W(g + f + 4, 0x1f0000u);
    W(s + 0x248, R(g + f + 0x24) & 0x2fffu);
    W(g + f + 0x24, 0x2fff0fffu);
    W(s + 0x24c, R(g + o) & 0x4000u);
    W(g + o, 0x40000000u);
    return 0;
}
static uint32_t min32(uint32_t a, uint32_t b) {
    return a < b ? a : b;
}
int dfs_post_timing(const dfs_prepare_io *io, uint64_t h, unsigned ch, uint64_t r,
                    uint32_t *value) {
    if (!valid(io, h, ch, r) || !value)
        return -2;
    unsigned type = R(r + 0x1b4);
#ifdef DDR_COLD_ONLY
    if (type != 8)
        return -2;
#endif
    uint64_t b = Q(h + 32 * ch), bank = (uint64_t)(R(b + 0x10008) & 3) << 20;
    uint32_t a = (R(b + bank + 8) >> 16) & 127u, t = (R(b + bank + 8) >> 24) & 127u;
    unsigned divshift = 1;
    uint32_t add = 2, w6 = 0, w7 = 0;
    if (type == 9) {
        if (R(Q(r + 0x228) + 0x60)) {
            t = t * 2u - 2u;
        } else {
            t = t * 4u - 2u;
            add = 4;
            divshift = 2;
        }
        w7 = R(b + bank + 0x590) >> 24;
        w6 = (R(b + bank + 0x590) >> 16) & 255u;
    } else
        t -= 2u;
    uint32_t q = (t + add) >> divshift, v = (R(b + bank + 0x580) >> 16) & 63u;
    uint32_t e = q <= 3 ? 3 - q : 0;
    if (type == 9) {
        v = min32(v, w7);
        t = min32(t, w6);
    }
    v >>= divshift;
    t >>= divshift;
    uint32_t u = min32(v, t), f = u <= 3 ? 3 - u : 0;
    if (f > e)
        e = f;
    uint32_t limit = ((a - 7u) >> 1) + 4u, total = e + v;
    *value = total < limit ? 0 : total - limit;
    return 0;
}
int dfs_state_restore(const dfs_prepare_io *io, uint64_t h, unsigned ch, uint64_t r) {
    if (!valid(io, h, ch, r))
        return -2;
    uint64_t g = Q(h + (ch < 2 ? 0xc8 : 0xd0)), c = Q(h + 32 * ch) + 0x10000, s = r + 32 * ch;
    uint32_t v;
    int rc = dfs_post_timing(io, h, ch, r, &v);
    if (rc)
        return rc;
    unsigned f = (ch & 1) * 0x30, o = (0x4c + (ch & 1)) * 4;
    W(s + 0x244, v);
    W(g + f + 0x18, v | 0xffff0000u);
    W(g + f + 4, R(s + 0x240) | 0x1f0000u);
    W(g + f + 0x24, R(s + 0x248) | 0x2fff0000u);
    W(g + o, R(s + 0x24c) | 0x40000000u);
    W(c + 0x180, R(s + 0x238));
    return 0;
}
static int invoke(const dfs_prepare_io *io, uint32_t fn, uint64_t a, uint64_t b, uint64_t c,
                  uint64_t d) {
    uint64_t args[6] = {a, b, c, d, 0, 0}, ret = 0;
    return io->helper(io->ctx, fn, args, &ret) < 0 ? -3 : 0;
}
int dfs_post_channels(const dfs_prepare_io *io, const dfs_prepare_mem *m, const dfs_prepare_plan *p,
                      uint64_t header) {
    if (!m || !p || !valid(io, m->h, 0, m->work_r) || !io->helper || !header || p->selector > 2 ||
        (p->type != 7 && p->type != 8))
        return -2;
    uint64_t h = m->h, r = m->work_r;
    unsigned active[4], used = 0;
    for (unsigned i = 0; i < 4; i++) {
        unsigned ch = R(h + 0xd8 + 4 * i);
        active[i] = ch;
        if (ch == 15)
            continue;
        if (ch > 3 || (used & (1u << ch)))
            return -2;
        used |= 1u << ch;
    }
    if (!used)
        return -2;
    for (unsigned i = 0; i < 4; i++) {
        unsigned ch = active[i];
        if (ch == 15)
            continue;
        uint64_t phy = Q(h + 32 * ch + 8);
        if (p->freq >= 533 && p->freq <= 1065) {
            W(phy + 4, R(phy + 4) | 0x20u);
            W(phy + 0x10, R(phy + 0x10) | 0x200u);
            if (invoke(io, 0x16c0, phy, 0, 0, 0))
                return -3;
            W(phy + 0x10, R(phy + 0x10) & ~0x200u);
        }
        if (R(h + 0xf8) == 1 && invoke(io, 0x22d4, ch, r, 0, 0))
            return -3;
        unsigned ranks = R(r + 108 * ch);
        if (invoke(io, 0x3af4, r, h, ch, ranks))
            return -3;
        unsigned idx = (R(header + 8) >> 16) & 255u;
        uint32_t f = (R(header + 4 * idx + 0x14) >> 11) & 127u;
        if (f) {
            unsigned mode = 0, en = 0;
            if (p->freq > 1065) {
                f *= 0x249f00u;
                mode = R(r + 108 * ch) == 1 ? 1 : 3;
                en = 1;
            }
            unsigned off = p->selector == 1   ? 0xa48
                           : p->selector == 2 ? 0xa58
                                              : 0xa24,
                     shift = p->selector ? 14 : 22;
            W(phy + off, (R(phy + off) & ~(3u << shift)) | (mode << shift));
            if (en)
                W(phy + 0xa28, (R(phy + 0xa28) & 0x80000000u) | f);
            off = p->selector ? off : 0xa28;
            shift = p->selector ? 17 : 31;
            W(phy + off, (R(phy + off) & ~(1u << shift)) | (en << shift));
        }
        int rc = dfs_state_restore(io, h, ch, r);
        if (rc)
            return rc;
    }
    return 0;
}
/* Keep the earlier API and test fixtures intact; this adapter replaces only
 * CCB4 and forwards every other call to the supplied ABI backend. */
typedef struct {
    const dfs_prepare_io *base;
    void (*delay)(void *, uint32_t);
    unsigned polls;
} save_adapter;
static uint32_t ar(void *v, uint64_t a) {
    save_adapter *s = v;
    return s->base->read(s->base->ctx, a);
}
static uint64_t aq(void *v, uint64_t a) {
    save_adapter *s = v;
    return s->base->read64(s->base->ctx, a);
}
static void aw(void *v, uint64_t a, uint32_t x) {
    save_adapter *s = v;
    s->base->write(s->base->ctx, a, x);
}
static void ad(void *v, uint32_t x) {
    save_adapter *s = v;
    s->delay(s->base->ctx, x);
}
static int ah(void *v, uint32_t fn, const uint64_t args[6], uint64_t *ret) {
    save_adapter *s = v;
    if (fn == 0xccb4) {
        *ret = 0;
        return dfs_state_save(s->base, args[0], (unsigned)args[1], args[2], s->polls);
    }
    return s->base->helper(s->base->ctx, fn, args, ret);
}
int dfs_switch_pretraining_state(const dfs_prepare_io *io, const dfs_prepare_mem *m,
                                 void (*delay)(void *, uint32_t), uint32_t freq, uint32_t bank,
                                 unsigned polls, dfs_prepare_plan *plan, dfs_pretrain_result *res) {
    if (!io || !io->read || !io->write || !io->read64 || !io->helper || !delay || !polls)
        return -2;
    save_adapter s = {io, delay, polls};
    dfs_prepare_io a = {&s, ar, aw, aq, ah};
    return dfs_switch_pretraining(&a, m, ad, freq, bank, polls, plan, res);
}
#undef R
#undef W
#undef Q

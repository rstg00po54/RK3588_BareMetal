#include "internal.h"

/* dfs_native */
#define R(a) s->base->read(s->base->ctx, (a))
#define W(a, v) s->base->write(s->base->ctx, (a), (v))
#define Q(a) s->base->read64(s->base->ctx, (a))
static int valid(const dfs_native *s) {
    return s && s->base && s->base->read && s->base->write && s->base->read64 && s->delay &&
           s->header && s->ref_hz && s->polls;
}
static void load(dfs_native *s, uint64_t addr, uint32_t *buf, unsigned n) {
    for (unsigned i = 0; i < n; i++)
        buf[i] = R(addr + 4 * i);
}
static void store(dfs_native *s, uint64_t addr, const uint32_t *buf, unsigned n) {
    for (unsigned i = 0; i < n; i++)
        W(addr + 4 * i, buf[i]);
}
static uint8_t byte(dfs_native *s, uint64_t addr) {
    return (uint8_t)(R(addr & ~3ull) >> ((addr & 3u) * 8));
}
static uint64_t rowaddr(dfs_native *s, unsigned f) {
    return s->header + (f <= 400 ? 0x140 : f <= 613 ? 0x155 : f <= 1066 ? 0x16a : 0x17f);
}
static void readrow(dfs_native *s, unsigned f, uint8_t row[21]) {
    uint64_t p = rowaddr(s, f);
    for (unsigned i = 0; i < 21; i++)
        row[i] = byte(s, p + i);
}
static int wait(dfs_native *s, uint64_t addr, uint32_t mask, uint32_t want) {
    for (unsigned i = 0; i < s->polls; i++)
        if ((R(addr) & mask) == want)
            return 0;
    return -2;
}
static uint32_t ar(void *v, uint64_t a) {
    dfs_native *s = v;
    return R(a);
}
static uint64_t aq(void *v, uint64_t a) {
    dfs_native *s = v;
    return Q(a);
}
static void aw(void *v, uint64_t a, uint32_t x) {
    dfs_native *s = v;
    W(a, x);
}
static void ad(void *v, uint32_t x) {
    dfs_native *s = v;
    s->delay(s->base->ctx, x);
}
struct native_channel_io {
    dfs_native *s;
    uint64_t ctl, phy;
};
static uint32_t pr(void *v, uint32_t o) {
    struct native_channel_io *c = v;
    return ar(c->s, c->phy + o);
}
static void pw(void *v, uint32_t o, uint32_t x) {
    struct native_channel_io *c = v;
    aw(c->s, c->phy + o, x);
}
static uint32_t cr(void *v, uint32_t o) {
    struct native_channel_io *c = v;
    return ar(c->s, c->ctl + o);
}
static uint32_t er(void *v, unsigned sp, uint32_t o) {
    return sp ? pr(v, o) : cr(v, o);
}
static void ew(void *v, unsigned sp, uint32_t o, uint32_t x) {
    struct native_channel_io *c = v;
    aw(c->s, (sp ? c->phy : c->ctl) + o, x);
}
/* 3114,3154,16c0 as in original instruction slices. */
static unsigned adjust_enter(void *v) {
    struct native_channel_io *c = v;
    dfs_native *s = c->s;
    uint64_t b = c->ctl + 0x10000;
    unsigned changed = !(R(b + 0x280) & 0x80000000u);
    if (changed)
        W(b + 0x280, R(b + 0x280) | 0x80000000u);
    W(b + 0x208, R(b + 0x208) | 1u);
    W(b + 0x208, R(b + 0x208) ^ 16u);
    return changed;
}
static void adjust_leave(void *v, unsigned changed) {
    struct native_channel_io *c = v;
    dfs_native *s = c->s;
    uint64_t b = c->ctl + 0x10000;
    if (changed)
        W(b + 0x280, R(b + 0x280) & 0x7fffffffu);
    W(b + 0x208, R(b + 0x208) & ~1u);
    W(b + 0x208, R(b + 0x208) ^ 16u);
}
static void phy_pulse(dfs_native *s, uint64_t b) {
    W(b + 0x50, R(b + 0x50) | 0x1000000u);
    ad(s, 1);
    W(b + 0x50, R(b + 0x50) & ~0x1000000u);
}
static void adjust_pulse(void *v) {
    struct native_channel_io *c = v;
    phy_pulse(c->s, c->phy);
}
static void channel_delay(void *v, uint32_t n) {
    struct native_channel_io *c = v;
    ad(c->s, n);
}
static int mrw(dfs_native *s, uint64_t b, uint32_t ranks, uint32_t mr, uint32_t value) {
    uint64_t c = b + 0x10000;
    if (wait(s, c + 0x90, 1, 0))
        return -2;
    W(c + 0x80, ranks << 4);
    W(c + 0x84, (mr << 8) | (value & 255));
    W(c + 0x80, R(c + 0x80) | 0x80000000u);
    if (wait(s, c + 0x80, 0x80000000u, 0))
        return -2;
    return wait(s, c + 0x90, 1, 0);
}
static int mrr(dfs_native *s, uint64_t b, uint32_t rank, uint32_t mr, uint64_t *out) {
    if (!b || rank < 1 || rank > 2 || mr > 255)
        return -1;
    uint64_t c = b + 0x10000;
    W(c + 0x80, 0x01000030u);
    if (wait(s, c + 0x90, 1, 0))
        return -2;
    W(c + 0x80, (rank << 4) | 1u);
    W(c + 0x84, mr << 8);
    W(c + 0x80, R(c + 0x80) | 0x80000000u);
    if (wait(s, c + 0x80, 0x80000000u, 0) || wait(s, c + 0x90, 0x10000u, 0x10000u))
        return -2;
    *out = R(c + 0x94) & 255u;
    return 0;
}
/* Byte updates below target the SRAM geometry block, never MMIO. */
static void putbyte(dfs_native *s, uint64_t a, uint32_t v) {
    uint64_t b = a & ~3ull;
    unsigned sh = (a & 3u) * 8;
    W(b, (R(b) & ~(255u << sh)) | ((v & 255u) << sh));
}
static void field(dfs_native *s, uint64_t a, uint32_t mask, uint32_t v) {
    putbyte(s, a, (byte(s, a) & ~mask) | (v & mask));
}
#ifndef DDR_COLD_ONLY
/* 1b64: mode 1 = DQ delay rows; mode 2 = other delay rows.
 * The original global H pointer is stored at image-base + 12610. */
static int phy_delay_copy(dfs_native *s, unsigned mode, unsigned ch, unsigned clear,
                          unsigned ranks) {
    if (ch > 3 || mode < 1 || mode > 2)
        return -1;
    uint64_t h = Q(s->header + 0x1040), b = h ? Q(h + 32 * ch + 8) : 0;
    if (!b)
        return -1;
    for (unsigned rank = 0; rank < 2; rank++)
        if (ranks & (1u << rank)) {
            if (mode == 1) {
                unsigned dst = rank ? 0xdd8 : 0xdd0, src = rank ? 0xdc8 : 0xdc0;
                W(b + dst, clear ? 0 : R(b + src));
                W(b + dst + 4, clear ? 0 : R(b + src + 4));
                for (unsigned i = 0; i < 10; i++) {
                    unsigned x = (rank ? 0x410 : 0x1f0) + 12 * i - (i == 9 ? 8 : 0);
                    unsigned y = (rank ? 0x500 : 0x490) + 12 * i - (i == 9 ? 8 : 0);
                    W(b + (rank ? 0x8e0 : 0x880) + 4 * i, clear ? 0 : R(b + x));
                    W(b + (rank ? (i == 9 ? 0x8e8 : 0x910) : 0x8b0) + 4 * i, clear ? 0 : R(b + y));
                }
            } else {
                unsigned dst = rank ? 0x814 : 0x7c0, src0 = rank ? 0x768 : 0x580,
                         src1 = rank ? 0x764 : 0x574;
                W(b + dst + 4, clear ? 0 : R(b + src0));
                W(b + dst, clear ? 0 : R(b + src1));
                unsigned d0 = rank ? 0x824 : 0x7cc, d1 = rank ? 0x854 : 0x7f4,
                         s0 = rank ? 0x770 : 0x190, s1 = rank ? 0x794 : 0x614;
                for (unsigned i = 0; i < 8; i++) {
                    unsigned off = (rank ? 4 : 12) * i;
                    W(b + d0 + 4 * i, clear ? 0 : R(b + s0 + off));
                    W(b + d1 + 4 * i, clear ? 0 : R(b + s1 + off));
                }
                W(b + d0 - 4, clear ? 0 : R(b + s0 - 4));
                W(b + d1 - 4, clear ? 0 : R(b + s1 - 4));
            }
        }
    return 0;
}
#endif
/* c6ec LPDDR4/4X geometry timing packing. LPDDR5 not implemented. */
static int pack_channel_timing(dfs_native *s, uint64_t h, unsigned ch, uint64_t r) {
    if (ch > 3 || !h || !r)
        return -1;
    uint32_t type = R(r + 0x1b4);
    if (type != 7 && type != 8)
        return -1;
    uint64_t p = Q(r + 0x228), t = Q(r + 0x230), ctl = Q(h + 32 * ch), dst = Q(h + 32 * ch + 24),
             g = r + 108 * ch;
    if (!p || !t || !ctl || !dst)
        return -1;
    uint64_t row = rowaddr(s, R(p + 0x2c));
    uint32_t v = (R(ctl + 0x10000) >> 16) & 15u, w = R(g + 0xc), sum = R(t + 0x24) + R(t + 0x28),
             u = R(t + 0x1ec), x = R(t + 0x1e8), half = R(t + 0x1f0) >> 1;
    field(s, g + 0x3c, 63, R(t + 0x40) / 2);
    field(s, g + 0x3e, 63, (u + R(t + 0x30) + sum) / 2);
    field(s, g + 0x3d, 63, (sum + R(t + 0x38) - half) / 2);
    putbyte(s, g + 0x3f, (half + sum + x) / 2 + 60);
    uint32_t z = byte(s, row + 13) + 4, tl = R(t + 0x6c);
    if (z < tl)
        z = tl;
    z = R(p + 0x40) == 1 ? z + x + 2 - R(t + 0xa8) - R(t + 0xc8) : z - u + x + 3;
    field(s, g + 0x40, 31, z / 2);
    field(s, g + 0x41, 31, (u + R(t + 0x4c) + 1) / 2);
    field(s, g + 0x42, 15, R(t + 0x44) / 2);
    field(s, g + 0x43, 63, R(t + 0x5c) / 2);
    field(s, g + 0x44, 15, 4);
    field(s, g + 0x45, 63, 12);
    field(s, g + 0x4c, 0xf7, 0x11);
    field(s, g + 0x4d, 0x7f, 0x11);
    uint32_t sz = (((8u << (w & 31u)) >> 3) << 1) * v;
    /* The original first clears low two bits, then sets bit 2. */
    uint32_t b = byte(s, g + 0x50) & ~3u;
    putbyte(s, g + 0x50, b | 4u);
    if (sz == 16)
        putbyte(s, g + 0x50, (b | 4u) & ~0x18u);
    else if (sz == 32)
        putbyte(s, g + 0x50, ((b | 4u) & ~0x18u) | 8u);
    else if (sz == 64)
        putbyte(s, g + 0x50, ((b | 4u) & ~0x18u) | 16u);
    else
        putbyte(s, g + 0x50, b | 0x1cu);
    field(s, g + 0x50, 0x60, 0x20);
    field(s, g + 0x48, 7, R(t + 0x48) / 2);
    field(s, g + 0x48, 0xf8, (uint32_t)byte(s, g + 0x41) << 3);
    field(s, g + 0x49, 15, byte(s, g + 0x42));
    static const unsigned off[] = {0x3c, 0x40, 0x44, 0x4c, 0x50, 0x48};
    for (unsigned i = 0; i < 6; i++)
        W(dst + off[i] - 0x2c, R(g + off[i]));
    return 0;
}
#ifdef DDR_COMPACT
/* 直接调用共享配置函数，不再递归进入通用 helper 调度器。 */
static __attribute__((noinline)) int compact_ctl_config(dfs_native *s, const uint64_t a[6]) {
    uint32_t p[37], t[171];
    uint8_t row[21];
    if (a[1] > 3 || a[3] > 3)
        return -1;
    uint64_t pp = Q(a[2] + 0x228), tt = Q(a[2] + 0x230), ctl = Q(a[0] + 32 * a[1]);
    load(s, pp, p, 37);
    load(s, tt, t, 171);
    readrow(s, p[0x2c / 4], row);
    struct ctl_write tr[32];
    int n = ctl_pack_lp4(p, t, R(a[0] + 0xf0), R(a[0] + 0xf4), (uint32_t)a[3], row, 0, tr);
    if (n < 0)
        return -2;
    for (int i = 0; i < n; i++) {
        uint32_t v = tr[i].value, o = tr[i].offset;
        if ((o & 0xfffff) == 0x5a4)
            v |= R(ctl + o) & 0xffffe0e0u;
        W(ctl + o, v);
    }
    W(tt + 0x134, t[0x134 / 4]);
    return 0;
}
static __attribute__((noinline)) int compact_phy_reset(dfs_native *s, const uint64_t a[6]) {
    if (a[1] > 3 || a[3] > 2 || R(a[2] + 0x1b4) < 7 || R(a[2] + 0x1b4) > 8)
        return -1;
    W(Q(a[0] + 32 * a[1] + 8) + (a[3] == 1 ? 0xbf0 : a[3] == 2 ? 0xbf4 : 0xa94), 9);
    return 0;
}
static __attribute__((noinline)) int compact_phy_config(dfs_native *s, const uint64_t a[6]) {
    uint32_t p[37], t[171];
    uint8_t row[21];
    if (a[1] > 3 || a[3] > 2 || a[4] > 3)
        return -1;
    load(s, Q(a[2] + 0x228), p, 37);
    load(s, Q(a[2] + 0x230), t, 171);
    readrow(s, p[0x2c / 4], row);
    struct native_channel_io c = {s, Q(a[0] + 32 * a[1]), Q(a[0] + 32 * a[1] + 8)};
    struct phy_io io = {&c, pr, pw, cr};
    uint64_t g = a[2] + 108 * a[1];
    return phy_lp4(&io, p, t, row, R(g), R(g + 0x18), R(g + 0x1c), (unsigned)a[3],
                   (unsigned)a[4], (unsigned)a[5]);
}
#endif
static int impl(dfs_native *, uint32_t, const uint64_t[6], uint64_t *);
static int cold_controller(dfs_native *s, const uint64_t a[6]) {
    if (a[1] > 3 || a[3] > 1 || !a[0] || !a[2])
        return -1;
    uint64_t h = a[0], r = a[2], b = Q(h + 32 * a[1]), p = Q(r + 0x228), t = Q(r + 0x230),
             c = b + 0x10000, g = r + 108 * a[1];
#ifndef DDR_COMPACT
    uint64_t out;
#endif
    uint32_t f = R(r + 0x1b0), type = R(p + 0x28), d = f / 24u;
    if (!b || !p || !t || !d || (type != 7 && type != 8))
        return -1;
    const uint64_t args[6] = {h, a[1], r, 0, 0, 0};
#ifdef DDR_COMPACT
    int rc = compact_ctl_config(s, args);
#else
    int rc = impl(s, 0x53e4, args, &out);
#endif
    if (rc)
        return rc;
#define COLD_M(o, mask, bits) W(c + (o), (R(c + (o)) & (uint32_t)(mask)) | (uint32_t)(bits))
    if (!a[3] || !R(r + 0x10))
        COLD_M(0x280, ~0u, 0x20000000u);
    W(c, (R(g) == 2 ? 0x03000000u : 0x01000000u) | (R(p + 0x34) == 16 ? 0x80000u : 0x40000u) |
             (!R(g + 0xc) ? 0x1000u : 0) | 2u);
    W(c + 0x200, R(h + 0xf4) ? 0x136u : 0);
    W(c + 0x288, 1);
    W(c + 0x508, 0x80008000u);
    W(c + 0xc94, (R(p + 0x44) ? 5u : 1u) | (R(p + 0x48) ? 2u : 0));
    uint32_t hi = ((R(t + 0x14) / d + 1023u) >> 10) + 1u,
             lo = ((R(t + 0xc) / d + 1023u) >> 10) + 1u;
    W(c + 0xd00, (hi << 16) | lo);
    W(c + 0xd04, (((R(t + 0x18) / d + 1023u) >> 10) + 1u) << 16);
    uint32_t head = R(s->header + 4 * byte(s, s->header + 0xa) + 0x14);
    COLD_M(0x380, ~4u, ((head >> 3) & 1u) << 2);
    COLD_M(0x394, 0xcfffffffu, 0);
    COLD_M(0xc90, 0xff000fffu, 0xf000);
    COLD_M(0x184, ~0u, 1);
    COLD_M(0x500, 0xffeefeeeu, 0x00100011u);
    W(c + 0x18c, 0);
    COLD_M(0x510, ~0u, 4);
    if (R(h + 0xf0)) {
        W(c + 0x104, 1);
        W(c + 0x108, 1);
        COLD_M(0x118, ~1u, 0);
    }
    COLD_M(0x518, ~0u, 1);
    for (unsigned i = 0; i < 4; i++) {
        uint64_t x = b + ((uint64_t)i << 20) + 0x804;
        W(x, (R(x) & 0xfff00000u) | 0xf0000u);
    }
    COLD_M(0x510, ~0u, 4);
#undef COLD_M
    return 0;
}
static int impl(dfs_native *s, uint32_t fn, const uint64_t a[6], uint64_t *out) {
    uint32_t r[214], p[37], t[171];
#ifndef DDR_COMPACT
    uint8_t row[21];
#endif
    *out = 0;
    switch (fn) {
#ifndef DDR_BOARD_NATIVE
        case 0xbad8: {
            if (!a[0] || !a[1] || a[2] > 1)
                return -1;
            uint64_t cru = Q(a[0] + 0x88);
            if (!cru)
                return -1;
            if (a[2] == 1) {
                W(a[1] + 0x34c, R(cru + 0x280));
                W(a[1] + 0x350, R(cru + 0x304));
                W(cru + 0x280, 0x03000000u);
                W(cru + 0x304, 0x0fc009c0u);
            } else {
                W(cru + 0x280, R(a[1] + 0x34c) | 0xffff0000u);
                W(cru + 0x304, R(a[1] + 0x350) | 0xffff0000u);
            }
            return 0;
        }
        case 0x175c: {
            if (!a[0] || a[1] > 3 || a[2] > 1)
                return -1;
            unsigned ch = (unsigned)a[1], sh = 4 * (ch & 1u);
            uint32_t mask = (1u << (7 - sh)) | (1u << (8 - sh)) | (1u << (12 - sh));
            W(a[0] + 4 * (0x294 + ch + ch / 2), (mask << 16) | (a[2] ? mask : 0));
            return 0;
        }
        case 0x169c: {
            if (!a[0])
                return -1;
            uint64_t b = a[0] + 0x10000;
            if (wait(s, b + 0xb90, 0x10000u, 0))
                return -2;
            W(b + 0xb8c, R(b + 0xb8c) | 0x10000u);
            return wait(s, b + 0xb90, 0x10000u, 0);
        }
        case 0xc6e8:
            return 0; /* original RET */
        case 0x5e38:
            return cold_controller(s, a);
        case 0x6aac: {
            if (!a[0] || !a[2] || a[1] > 3 || a[3] > 1 || a[4] > 1)
                return -1;
            uint64_t phy = Q(a[0] + 32 * a[1] + 8);
            if (!phy)
                return -1;
            uint32_t type = R(Q(a[2] + 0x228) + 0x28);
            if (type != 7 && type != 8)
                return -1;
            const uint64_t args[6] = {a[0], a[1], a[2], 0, 0, a[4]};
#ifdef DDR_COMPACT
            int rc = a[3] ? compact_phy_reset(s, args) : compact_phy_config(s, args);
#else
            int rc = impl(s, a[3] ? 0x6180 : 0x6214, args, out);
#endif
            if (rc)
                return rc;
            if (a[3])
                W(phy, R(phy) & 0xfcf7ffffu);
            else
                W(phy + 0xa1c, R(phy + 0xa1c) & 0xfffbffffu);
            return 0;
        }
        case 0x2944: {
            if (!a[0] || !a[2] || a[1] > 3 || a[3] > 1)
                return -1;
            uint64_t h = a[0], ch = a[1], ctl = Q(h + 32 * ch), phycru = Q(h + 32 * ch + 16),
                     cru = Q(h + 0x88), grf = Q(h + (ch < 2 ? 0xc8 : 0xd0));
            uint32_t type = R(a[2]);
            if (!ctl || !phycru || !cru || !grf || (type != 7 && type != 8))
                return -1;
            pll_io io = {s, ar, aw, ad};
            return dfi_pll_switch(&io, ctl, phycru, cru, grf, (uint32_t)ch, type, (uint32_t)a[3],
                                  s->ref_hz, (uint32_t)a[4],
                                  R(s->header + 4 * byte(s, s->header + 0xa) + 0xc), s->polls, 1);
        }
#endif
        case 0x16c0:
            if (!a[0])
                return -1;
            phy_pulse(s, a[0]);
            return 0;
        case 0x3af4: {
            if (!a[0] || !a[1] || a[2] > 3 || a[3] > 2 || a[4] || a[5])
                return -1;
            uint32_t type = R(a[0] + 0x1b4);
            uint64_t tptr = Q(a[0] + 0x230);
            struct native_channel_io c = {s, Q(a[1] + 32 * a[2]), Q(a[1] + 32 * a[2] + 8)};
            if ((type != 7 && type != 8) || !tptr || !c.ctl || !c.phy)
                return -1;
            adjust_full_io io = {
                {pr, pw, &c}, adjust_enter, adjust_leave, adjust_pulse, channel_delay};
            uint32_t reject = 0;
            int rc = adjust_3af4(&io, type, R(tptr), (unsigned)a[3], R(tptr + 0x44),
                                 R(tptr + 0x1ec), 0, 0, s->polls, &reject);
            *out = reject;
            return rc ? rc : reject ? -5 : 0;
        }
#ifndef DDR_COLD_ONLY
        case 0x1b64:
            return phy_delay_copy(s, (unsigned)a[0], (unsigned)a[1], (unsigned)a[2],
                                  (unsigned)a[3]);
#endif
        case 0xc6ec:
            return pack_channel_timing(s, a[0], (unsigned)a[1], a[2]);
#ifndef DDR_COLD_ONLY
        case 0xa0c: /* only aligned word-range memset used by DFS */
            if ((a[0] | a[2]) & 3u || a[2] > 0x358)
                return -1;
            for (uint64_t i = 0; i < a[2]; i += 4)
                W(a[0] + i, (uint32_t)(a[1] & 255) * 0x01010101u);
            *out = a[0];
            return 0;
        case 0xa28: /* bounded aligned memmove; vendor calls use disjoint objects */
            if ((a[0] | a[1] | a[2]) & 3u || a[2] > 0x358)
                return -1;
            if (a[0] != a[1]) {
                load(s, a[1], r, (unsigned)a[2] / 4);
                store(s, a[0], r, (unsigned)a[2] / 4);
            }
            *out = a[0];
            return 0;
#endif
        case 0x6dc4:
            if ((a[0] | a[1] | a[2]) & 3u || !a[0] || !a[1] || !a[2] || a[4] < 7 || a[4] > 8)
                return -1;
            load(s, a[0], r, 214);
            if (params_lp4(r, p, t, (unsigned)a[3], (unsigned)a[4], (unsigned)a[5]))
                return -2;
            /* Rebase to caller's address space, not local arrays. */
            r[0x228 / 4] = (uint32_t)a[1];
            r[0x22c / 4] = (uint32_t)(a[1] >> 32);
            r[0x230 / 4] = (uint32_t)a[2];
            r[0x234 / 4] = (uint32_t)(a[2] >> 32);
            store(s, a[0], r, 214);
            store(s, a[1], p, 37);
            store(s, a[2], t, 171);
            return 0;
#ifndef DDR_COLD_ONLY
        case 0x3228:
            if (a[0] < 7 || a[0] > 8)
                return -1;
            *out = rowaddr(s, (unsigned)a[1]);
            return 0;
#endif
#ifndef DDR_BOARD_NATIVE
        case 0x17bc: {
            if (a[1] > 3 || a[2] > 1)
                return -1;
            pll_io io = {s, ar, aw, ad};
            uint32_t h = R(s->header + 4 * byte(s, s->header + 0xa) + 0xc);
            return pll_program(&io, Q(a[0] + 32 * a[1] + 0x10), Q(a[0] + 0x88), s->ref_hz,
                               (uint32_t)a[3], (uint32_t)a[2], h, 1);
        }
#ifdef DDR_COMPACT
        case 0x53e4:
            return compact_ctl_config(s, a);
#else
        case 0x53e4: {
            if (a[1] > 3 || a[3] > 3)
                return -1;
            uint64_t pp = Q(a[2] + 0x228), tt = Q(a[2] + 0x230), ctl = Q(a[0] + 32 * a[1]);
            load(s, pp, p, 37);
            load(s, tt, t, 171);
            readrow(s, p[0x2c / 4], row);
            struct ctl_write tr[32];
            int n = ctl_pack_lp4(p, t, R(a[0] + 0xf0), R(a[0] + 0xf4), (uint32_t)a[3], row, 0, tr);
            if (n < 0)
                return -2;
            for (int i = 0; i < n; i++) {
                uint32_t v = tr[i].value, o = tr[i].offset;
                if ((o & 0xfffff) == 0x5a4)
                    v |= R(ctl + o) & 0xffffe0e0u;
                W(ctl + o, v);
            }
            W(tt + 0x134, t[0x134 / 4]);
            return 0;
        }
#endif
#endif
        case 0x2730:
            W(a[0] + 0x10c80, 1);
            return wait(s, a[0] + 0x10c84, 1, 1);
        case 0x2dd8:
            return mrr(s, a[0], (uint32_t)a[1], (uint32_t)a[2], out);
        case 0x2290:
            return mrw(s, a[0], (uint32_t)a[1], (uint32_t)a[2], (uint32_t)a[3]);
#ifndef DDR_COLD_ONLY
        case 0x6b34: {
            if (a[1] > 3 || (a[2] != 7 && a[2] != 8))
                return -1;
            uint64_t b = a[0], f = b + (a[1] << 20);
            uint32_t v;
            if (mrw(s, b, 3, 3, R(f + 0x504) >> 16))
                return -2;
            v = R(f + 0x500);
            if (mrw(s, b, 3, 1, v >> 16) || mrw(s, b, 3, 2, v))
                return -2;
            v = R(f + 0x508);
            if (mrw(s, b, 3, 11, v >> 16) || mrw(s, b, 3, 12, v))
                return -2;
            v = R(f + 0x50c);
            if (a[2] == 7) {
                if (mrw(s, b, 3, 22, v >> 16))
                    return -2;
            } else {
                if (mrw(s, b, 1, 22, v >> 16) || mrw(s, b, 2, 22, ((v >> 16) & 0xc7u) | 0x28))
                    return -2;
            }
            return mrw(s, b, 3, 14, v);
        }
#endif
        case 0x2748: {
            if (a[1] > 3 || (a[3] != 7 && a[3] != 8))
                return -1;
            load(s, a[2], r, 27);
            uint64_t cap = rank_capacity(r, 0, (uint32_t)a[3]);
            if (r[0] == 2) {
                uint64_t z = rank_capacity(r, 1, (uint32_t)a[3]);
                if (z > cap)
                    cap = z;
            }
            uint32_t size = (uint32_t)(cap >> ((20u + r[3] - r[4]) & 63u));
            uint64_t b = a[0], c = b + 0x10000, f = b + (a[1] << 20);
            uint32_t v = R(c + 0x200), freq = (uint32_t)a[4];
            uint32_t ns = size <= 256 ? 130 : size <= 512 ? 180 : size <= 1024 ? 280 : 380;
            uint32_t n1 = size <= 256 ? 60 : size <= 512 ? 90 : size <= 1024 ? 140 : 190;
            uint32_t n2 = size <= 256 ? 60 : 90;
            uint32_t t1 = ((v & 0x100 ? n1 : ns) * freq + 999u) / 1000u;
            uint32_t t0 = (ns + 7u) * freq + (freq >> 1) + 999u;
            t0 = t0 <= 1999 ? 2 : t0 / 1000u;
            uint32_t t2 = (n2 * freq + 999u) / 1000u;
            W(c + 0xc80, 0);
            W(f + 0x604, (R(f + 0x604) & 0xfffff000u) | t1);
            W(f + 0x38, (R(f + 0x38) & 0xffffff00u) | t0);
            W(f + 0x608, (R(f + 0x608) & 0xff00ffffu) | (t2 << 16));
            W(c + 0xc80, 1);
            return wait(s, c + 0xc84, 1, 1);
        }

#ifndef DDR_BOARD_NATIVE
#ifdef DDR_COMPACT
        case 0x6180:
            return compact_phy_reset(s, a);
        case 0x6214:
            return compact_phy_config(s, a);
#else
        case 0x6180:
            if (a[1] > 3 || a[3] > 2 || R(a[2] + 0x1b4) < 7 || R(a[2] + 0x1b4) > 8)
                return -1;
            W(Q(a[0] + 32 * a[1] + 8) + (a[3] == 1 ? 0xbf0 : a[3] == 2 ? 0xbf4 : 0xa94), 9);
            return 0;
        case 0x6214: {
            if (a[1] > 3 || a[3] > 2 || a[4] > 3)
                return -1;
            load(s, Q(a[2] + 0x228), p, 37);
            load(s, Q(a[2] + 0x230), t, 171);
            readrow(s, p[0x2c / 4], row);
            struct native_channel_io c = {s, Q(a[0] + 32 * a[1]), Q(a[0] + 32 * a[1] + 8)};
            struct phy_io io = {&c, pr, pw, cr};
            uint64_t g = a[2] + 108 * a[1];
            return phy_lp4(&io, p, t, row, R(g), R(g + 0x18), R(g + 0x1c), (unsigned)a[3],
                           (unsigned)a[4], (unsigned)a[5]);
        }
#endif
        case 0x32a0: {
            if (a[1] > 3 || a[3] > 3 || a[4] > 2)
                return -1;
            load(s, a[2], r, 214);
            struct native_channel_io c = {s, Q(a[0] + 32 * a[1]), Q(a[0] + 32 * a[1] + 8)};
            struct electrical_io io = {&c, er, ew};
            int rc = electrical_lp4(&io, r, (unsigned)a[1], (unsigned)a[3], (unsigned)a[4],
                                    (unsigned)a[5]);
            if (rc)
                return rc;
            store(s, a[2], r, 214);
            return 0;
        }
#endif
#ifndef DDR_COLD_ONLY
        case 0xccb4:
            return dfs_state_save(s->base, a[0], (unsigned)a[1], a[2], s->polls);
#endif
        default:
            if (!s->base->helper)
                return -3;
            return s->base->helper(s->base->ctx, fn, a, out);
    }
}
int dfs_native_call(dfs_native *s, uint32_t fn, const uint64_t a[6], uint64_t *out) {
    if (!valid(s) || !a || !out)
        return -1;
    int rc = impl(s, fn, a, out);
    if (rc < 0)
        s->last_failed = fn;
    return rc;
}
static int ah(void *v, uint32_t fn, const uint64_t a[6], uint64_t *out) {
    return dfs_native_call(v, fn, a, out);
}
int dfs_native_pretraining(dfs_native *s, const dfs_prepare_mem *m, uint32_t freq, uint32_t bank,
                           dfs_prepare_plan *p, dfs_pretrain_result *r) {
    if (!valid(s))
        return -1;
    s->last_failed = 0;
    dfs_prepare_io io = {s, ar, aw, aq, ah};
    return dfs_switch_pretraining(&io, m, ad, freq, bank, s->polls, p, r);
}

#ifdef DDR_BOARD_NATIVE
#include "../board/cold_channel.inc"
#else
static int cold_call(void *v, uint32_t fn, const uint64_t a[6]) {
    uint64_t out;
    return dfs_native_call(v, fn, a, &out);
}
#endif
int channel_native_lp4(dfs_native *s, uint64_t h, uint64_t r, unsigned mode) {
    if (!valid(s) || !h || !r || mode > 1)
        return -1;
    s->last_failed = 0;
    struct channel_config q = {0};
    q.h = h;
    q.r = r;
    q.mode = mode;
    q.bank = R(h + 0xfc);
    q.h100 = R(h + 0x100);
    q.type = R(r + 0x1b4);
    q.freq = R(r + 0x1b0);
    q.h_e8 = R(h + 0xe8);
    q.h_ec = R(h + 0xec);
    q.reset = Q(h + 0x88);
    q.grf[0] = Q(h + 0xc8);
    q.grf[1] = Q(h + 0xd0);
    uint64_t p = Q(r + 0x228), t = Q(r + 0x230);
    if (!q.reset || !p || !t || q.bank || q.h100 || (q.type != 7 && q.type != 8) ||
        (q.freq != 528 && q.freq != 1848) || R(p + 0x28) != q.type || R(p + 0x2c) != q.freq)
        return -1;
    q.row_byte1 = byte(s, rowaddr(s, q.freq) + 1);
    for (unsigned i = 0; i < 4; i++) {
        uint64_t g = r + 108 * i;
        q.active[i] = R(h + 0xd8 + 4 * i);
        q.b[i] = Q(h + 32 * i);
        q.phy[i] = Q(h + 32 * i + 8);
        q.cru[i] = Q(h + 32 * i + 16);
        q.ranks[i] = R(g);
        q.col[i] = R(g + 4);
        q.geom8[i] = R(g + 8);
        q.geom14[i] = R(g + 0x14);
        q.row0[i] = R(g + 0x18);
        q.row1[i] = R(g + 0x1c);
        q.map[i] = R(g + 0x38);
    }
    for (unsigned i = 0; i < 4; i++) {
        unsigned ch = q.active[i];
        if (ch == 15)
            continue;
        if (ch > 3 || !q.b[ch] || !q.phy[ch] || !q.cru[ch] || !q.grf[ch / 2])
            return -1;
    }
#ifdef DDR_BOARD_NATIVE
    int rc = board_channel_init(s, &q, s->polls);
#else
    struct channel_io io = {s, ar, aw, ad, cold_call};
    int rc = channel_lp4(&io, &q, s->polls);
#endif
    if (rc)
        return rc;
    /* channel_lp4 stores row index in q; publish to original R geometry. */
    for (unsigned i = 0; i < 4; i++) {
        unsigned ch = q.active[i];
        if (ch < 4)
            W(r + 108 * ch + 0x38, q.map[ch]);
    }
    return 0;
}

/* Checked composition for one deliberately narrow high-frequency LP4 path.
 * No optional F8 diagnostic/finalizer branch. No claim of full 75d8 equivalence. */
int dfs_native_high(dfs_native *s, const dfs_prepare_mem *m, uint32_t freq, uint32_t bank,
                    uint32_t records[4][532], dfs_high_result *res) {
    if (!res)
        return -1;
    *res = (dfs_high_result){0, 15, 0, 0};
    if (!valid(s) || !m || !records || !m->h || !m->active_r || !m->work_r || !m->p || !m->t ||
        m->active_r == m->work_r || freq != 1848 || bank > 3)
        return res->error = -1;
    uint64_t h = m->h;
    unsigned used = 0;
    uint32_t active[4];
    uint64_t phy[4];
    if (R(h + 0xf8) != 0 || (R(m->active_r + 0x1b4) != 7 && R(m->active_r + 0x1b4) != 8) ||
        Q(s->header + 0x1040) != h)
        return res->error = -1;
    for (unsigned i = 0; i < 4; i++) {
        phy[i] = Q(h + 32 * i + 8);
        active[i] = R(h + 0xd8 + 4 * i);
        unsigned ch = active[i];
        if (ch == 15)
            continue;
        if (ch > 3 || (used & (1u << ch)) || !Q(h + 32 * ch) || !Q(h + 32 * ch + 8) ||
            !Q(h + 32 * ch + 16) || !Q(h + 32 * ch + 24))
            return res->error = -1;
        unsigned n = R(m->active_r + 108 * ch), slot_n = R(m->active_r + 108 * i);
        if (n < 1 || n > 2 || slot_n < 1 || slot_n > 2)
            return res->error = -1;
        used |= 1u << ch;
    }
    /* Snapshot always uses CH0, even for sparse channel lists. */
    if (!(used & 1) || !phy[0] || !Q(h + 16) || !Q(h + 0x88) || !Q(h + 0xc8) ||
        ((used & 12) && !Q(h + 0xd0)))
        return res->error = -1;
    if (bank && (R(phy[0] + 0xb8) >> 30) == 3)
        return res->error = -4;
    uint32_t stored = R(s->header + 0x3434);
    /* Invalidate old target record before changing hardware; no new marker on failure. */
    records[bank][0] = 0;
    dfs_prepare_plan plan;
    dfs_pretrain_result pre;
    res->stage = 1;
    int rc = dfs_native_pretraining(s, m, freq, bank, &plan, &pre);
    if (rc) {
        res->channel = pre.slot;
        res->error = rc;
        res->helper = s->last_failed;
        return rc;
    }
    struct native_channel_io c[4];
    struct dfs_training_channel tc[4] = {0};
    for (unsigned i = 0; i < 4; i++)
        if (used & (1u << i)) {
            c[i] = (struct native_channel_io){s, Q(h + 32 * i), phy[i]};
            tc[i].io = (struct cold_io){&c[i], er, ew, channel_delay};
            tc[i].rank_count = R(m->work_r + 108 * i);
            tc[i].stored = stored;
        }
    res->stage = 2;
    struct dfs_training_result tr = {0, 15, 0};
    rc = dfs_training_checked(tc, active, freq, plan.selector, bank, s->polls, &tr);
    if (rc) {
        res->channel = tr.channel;
        res->error = rc;
        res->helper = 0x41b8;
        return rc;
    }
    res->stage = 3;
    const dfs_prepare_io pio = {s, ar, aw, aq, ah};
    rc = dfs_post_channels(&pio, m, &plan, s->header);
    if (rc) {
        res->error = rc;
        res->helper = s->last_failed;
        return rc;
    }
    res->stage = 4;
    uint32_t work[214];
    load(s, m->work_r, work, 214);
    const dfs_io sio = {ar, aw, s};
    rc =
        dfs_clock_snapshot(&sio, phy[0], Q(h + 16), Q(h + 0x88), s->ref_hz, work[0], records[bank]);
    /* Snapshot reports the calculated rate, not a measured clock. Reject a
  * mismatch before writing the vendor completion marker. */
    if (!rc && records[bank][1] != freq)
        rc = -6;
    if (!rc)
        rc = dfs_save_training_tail(&sio, phy, active, work, bank, records);
    if (!rc)
        rc = dfs_finish_geometry(records[bank], work, active);
    if (rc) {
        records[bank][0] = 0;
        res->error = rc;
        return rc;
    }
    res->stage = 5;
    return 0;
}


typedef struct {
    dfs_native *s;
    main_helper9 external;
    void *ctx;
} main_native_ctx;
static int main_call(void *v, uint32_t fn, const uint64_t a[9]) {
    main_native_ctx *c = v;
    dfs_native *s = c->s;
    uint64_t out;
    if (fn == 0x41b8) {
        if (a[1] > 3 || a[4] || a[5] || a[6] != 0x18 || a[7] != 1 || a[8] != 255)
            return -1;
        struct native_channel_io ch = {s, Q(a[0] + 32 * a[1]), Q(a[0] + 32 * a[1] + 8)};
        struct cold_io io = {&ch, er, ew, channel_delay};
        return training_high_dispatch_ex(&io, R(a[3] + 0x1b0), (unsigned)a[2], 0, 0, 0x18, s->polls,
                                         1, R(s->header + 0x3434));
    }
    if (fn == 0x89dc)
        return c->external ? c->external(c->ctx, fn, a)
                           : channel_native_lp4(s, a[0], a[1], (unsigned)a[2]);
    if (fn == 0x6da4)
        return c->external ? c->external(c->ctx, fn, a) : -3;
    return dfs_native_call(s, fn, a, &out);
}
int main_second_native(dfs_native *s, uint64_t h, uint64_t r, uint64_t p, uint64_t t,
                       main_helper9 external, void *ctx, main_second_result *res) {
    if (!valid(s) || !external) {
        if (res)
            *res = (main_second_result){0, 15, 0, 0, -1};
        return -1;
    }
    main_native_ctx c = {s, external, ctx};
    main_second_io io = {s->base, &c, main_call, s->header};
    return main_second_lp4(&io, h, r, p, t, res);
}

/* Native 89dc; 6da4 diagnostic output is optional. */
static int main_cold_call(void *v, uint32_t fn, const uint64_t a[9]) {
    main_native_ctx *c = v;
    if (fn == 0x89dc)
        return channel_native_lp4(c->s, a[0], a[1], (unsigned)a[2]);
    /* 6da4 -> 10e4 -> eb0/dac: diagnostics only. NULL explicitly suppresses
  * UART/log output, not a bit-for-bit recreation of the original. */
    if (fn == 0x6da4 && !c->external)
        return 0;
    return main_call(v, fn, a);
}
int main_second_cold_native(dfs_native *s, uint64_t h, uint64_t r, uint64_t p, uint64_t t,
                            main_helper9 report, void *ctx, main_second_result *res) {
    if (!valid(s)) {
        if (res)
            *res = (main_second_result){0, 15, 0, 0, -1};
        return -1;
    }
    main_native_ctx c = {s, report, ctx};
    main_second_io io = {s->base, &c, main_cold_call, s->header};
    return main_second_lp4(&io, h, r, p, t, res);
}



struct native_probe_ctx {
    dfs_native *s;
    uint64_t h;
    unsigned ch;
    uint32_t helper;
    int error;
};
static int probe_status(void *v) {
    return ((struct native_probe_ctx *)v)->error;
}
static uint32_t probe_rd(void *v, uint64_t a) {
    return ar(((struct native_probe_ctx *)v)->s, a);
}
static void probe_wr(void *v, uint64_t a, uint32_t x) {
    aw(((struct native_probe_ctx *)v)->s, a, x);
}
static int probe_train(void *v, unsigned ch, unsigned op) {
    struct native_probe_ctx *n = v;
    dfs_native *s = n->s;
    n->ch = ch;
    n->helper = 0x41b8;
    struct native_channel_io c = {s, Q(n->h + 32 * ch), Q(n->h + 32 * ch + 8)};
    struct cold_io io = {&c, er, ew, channel_delay};
    uint32_t chosen;
    int rc = op == 16  ? cold_mr12_scan(&io, s->polls, 0, &chosen)
             : op == 8 ? cold_mode8(&io, 0, s->polls)
                       : -1;
    return n->error = rc;
}
static uint32_t probe_mrr(void *v, unsigned ch, unsigned rank, unsigned mr) {
    struct native_probe_ctx *n = v;
    dfs_native *s = n->s;
    uint64_t out = 0;
    n->ch = ch;
    n->helper = 0x2dd8;
    n->error = mrr(s, Q(n->h + 32 * ch), rank, mr, &out);
    return (uint32_t)out;
}
static void probe_mrw(void *v, unsigned ch, unsigned ranks, unsigned mr, unsigned value) {
    struct native_probe_ctx *n = v;
    dfs_native *s = n->s;
    n->ch = ch;
    n->helper = 0x2290;
    n->error = mrw(s, Q(n->h + 32 * ch), ranks, mr, value);
}
static void probe_pulse(void *v, unsigned ch) {
    struct native_probe_ctx *n = v;
    dfs_native *s = n->s;
    n->ch = ch;
    n->helper = 0x16c0;
    phy_pulse(s, Q(n->h + 32 * ch + 8));
}
int main_probe_native(dfs_native *s, uint64_t h, uint64_t r, unsigned attempt,
                      main_first_result *res) {
    if (!res)
        return -1;
    *res = (main_first_result){0, 15, 0, 0};
    if (!valid(s) || !h || !r || attempt > 2 || R(h + 0xfc) || R(h + 0x100) || R(r + 0x1b0) != 528)
        return res->error = -1;
    struct probe_state q;
    q.type = R(r + 0x1b4);
    q.freq = 528;
    q.attempt = attempt;
    unsigned used = 0;
    if (q.type != 7 && q.type != 8)
        return res->error = -1;
    for (unsigned i = 0; i < 4; i++) {
        unsigned ch = q.active[i] = R(h + 0xd8 + 4 * i);
        if (ch == 15)
            continue;
        if (ch > 3 || (used & (1u << ch)) || !Q(h + 32 * ch) || !Q(h + 32 * ch + 8))
            return res->error = -1;
        used |= 1u << ch;
        q.b[ch] = Q(h + 32 * ch);
        q.phy[ch] = Q(h + 32 * ch + 8);
        load(s, r + 108 * ch, q.g[ch], 27);
    }
    if (!(used & 1))
        return res->error = -1;
    struct native_probe_ctx n = {s, h, 15, 0, 0};
    struct probe_io io = {&n, probe_rd, probe_wr, probe_train, probe_mrr, probe_mrw, probe_pulse};
    res->stage = 3;
    int rc = probe_lp4_checked(&io, &q, probe_status);
    if (rc) {
        res->channel = n.ch;
        res->helper = n.helper;
        return res->error = rc;
    }
    /* Commit geometry only after every active channel succeeds. No degraded-channel retry. */
    for (unsigned i = 0; i < 4; i++)
        if (used & (1u << i))
            store(s, r + 108 * i, q.g[i], 27);
    res->stage = 4;
    return 0;
}
int main_first_native(dfs_native *s, uint64_t h, uint64_t r, uint64_t p, uint64_t t, unsigned type,
                      main_first_result *res) {
    if (!res)
        return -1;
    *res = (main_first_result){0, 15, 0, 0};
    if (!valid(s) || !h || !r || !p || !t || (type != 7 && type != 8) || R(h + 0xfc) ||
        R(h + 0x100))
        return res->error = -1;
    unsigned used = 0;
    for (unsigned i = 0; i < 4; i++) {
        unsigned ch = R(h + 0xd8 + 4 * i);
        if (ch == 15)
            continue;
        if (ch > 3 || (used & (1u << ch)) || !Q(h + 32 * ch) || !Q(h + 32 * ch + 8) ||
            !Q(h + 32 * ch + 16) || !Q(h + (ch < 2 ? 0xc8 : 0xd0)))
            return res->error = -1;
        used |= 1u << ch;
    }
    if (!(used & 1) || !Q(h + 0x88))
        return res->error = -1;
    uint64_t a[6] = {r, p, t, 528, type, 0}, out;
    res->stage = 1;
    int rc = dfs_native_call(s, 0x6dc4, a, &out);
    if (rc) {
        res->helper = 0x6dc4;
        return res->error = rc;
    }
    res->stage = 2;
    rc = channel_native_lp4(s, h, r, 0);
    if (rc) {
        res->helper = s->last_failed;
        return res->error = rc;
    }
    return main_probe_native(s, h, r, 0, res);
}
/* Checked cold core: no map publication, no retry, no claim of DRAM usability. */
int main_cold_lp4_native(dfs_native *s, uint64_t h, uint64_t r, uint64_t p, uint64_t t,
                         unsigned type, main_cold_result *res) {
    if (!res)
        return -1;
    res->first = (main_first_result){0, 15, 0, 0};
    res->second = (main_second_result){0, 15, 0, 0, 0};
    if (!valid(s) || (type != 7 && type != 8))
        return res->first.error = -1;
    unsigned ix = byte(s, s->header + (type == 7 ? 0x18 : 0x20));
    if ((R(s->header + 4 * ix) & 0xfff) != 1848)
        return res->first.error = -1;
    int rc = main_first_native(s, h, r, p, t, type, &res->first);
    if (rc)
        return rc;
    return main_second_cold_native(s, h, r, p, t, 0, 0, &res->second);
}
#undef R
#undef W
#undef Q
#undef COLD_M

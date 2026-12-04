#include "internal.h"

/* phy_lp4 */
/* 0x6214, type 7/8 only, ordinary modes 0..2 and bank 0..3.
 * Unsigned 32-bit arithmetic preserves original W-register truncation. */

#define T(o) t[(o) / 4]
#define P(o) p[(o) / 4]
#define R(o) io->read_phy(io->ctx, (o))
#define W(o, v) io->write_phy(io->ctx, (o), (v))
#define B(i) ((uint32_t)row[i])
#ifdef DDR_RMW_COMPACT
static __attribute__((noinline, noclone)) void phy_rmw(const struct phy_io *io, uint32_t off,
                                                       uint32_t mask, uint32_t bits) {
    uint32_t old = io->read_phy(io->ctx, off);
    io->write_phy(io->ctx, off, (old & mask) | bits);
}
#define M(o, mask, bits) phy_rmw(io, (o), (mask), (bits))
#else
#define M(o, mask, bits) W((o), (R(o) & (uint32_t)(mask)) | (uint32_t)(bits))
#endif
int phy_lp4(const struct phy_io *io, const uint32_t p[37], const uint32_t t[171],
            const uint8_t row[21], unsigned ranks, unsigned row0, unsigned row1, unsigned mode,
            unsigned bank, unsigned flag) {
    if (!io || !io->read_phy || !io->write_phy || !io->read_ctl || !p || !t || !row || mode > 2 ||
        bank > 3 || (P(0x28) != 7 && P(0x28) != 8))
        return -1;
    uint32_t m15 = ranks == 1 ? 0 : B(3) & 1, m5 = flag ? B(4) & 1 : 1;
    uint32_t delay = (P(0x2c) * 46u / 1000u + 999u + 8u * T(0)) / 1000u;
    uint32_t a = mode == 0 ? 0xa2c : mode == 1 ? 0xa3c : 0xa4c;
    W(a, (T(0xa0) << 14) | (T(0x274) << 18) | T(0x1ec) | (delay << 6));
    W(a + 4, (T(0x38) << 8) | (T(0x24) << 14) | 0x67c00008u);
    W(a + 8,
      (T(0x9c) << 6) | (T(0x2c) << 13) | ((T(0x1f0) / 2 - T(0x1ec) + T(0x1e8) + T(0x50)) << 21));
    uint32_t cb = bank << 20;
    uint32_t mr = io->read_ctl(io->ctx, cb + 0x500);
    M(0xa80, 0xffffff00, mr >> 16);
    M(0xa80, 0xffff00ff, (mr & 0xffff) << 8);
    mr = io->read_ctl(io->ctx, cb + 0x508);
    M(0xa80, 0xff00ffff, mr & 0xffff0000);
    M(0xa80, 0x00ffffff, mr << 24);
    mr = io->read_ctl(io->ctx, cb + 0x504);
    M(0xa84, 0xffffff00, mr & 0xffff);
    if (mode == 0) {
        W(0xa38, 0x80);
        M(0, 0xffffc0c0, T(0x1e8) | (T(0x1f0) == 16 ? 0x1000 : 0x2000));
        M(0xa1c, 0xffffffc0, T(0x1e8));
        M(0, 0xf7ffffff, ((mr >> 17) & 1) << 27);
        M(0xb8, 0xfffff000, T(0) & 0xfff);
        M(0xb0, 0xfff800fe, 0x2ef00 | B(0));
        M(4, 0xcfffffff, (m15 << 29) | (m5 << 28));
        W(0xc, (B(2) << 30) | (B(9) << 31) | (B(6) << 24) | (B(8) << 29) | (B(13) << 16) |
                   (B(5) << 20) | (B(12) << 12) | 0x300);
        M(0x14, 0xffbfffff, (B(15) & 1) << 22);
        if (row0 > 17 || (ranks > 1 && row1 > 17))
            M(0x14, ~0u, 0x80000000);
        M(0, 0xfbff7fbf, (B(10) << 15) | (B(14) << 26) | (B(7) << 6));
        M(0x18, 0xfff3b9bc, B(11) | 0xc4440);
        M(0x10, 0xfffff7ff, B(15) << 11);
        M(0x400, 0xffffff00, B(16) | (B(16) << 4));
    } else {
        uint32_t delta = mode == 1 ? 0 : 4;
        M(mode == 1 ? 0xa48 : 0xa58, 0xe07fffff, 8u << 23);
        W(0xc4 + delta, (B(0) << 30) | (B(1) << 31) | 0x30800000);
        M(0xbc + delta, 0xff,
          (B(9) << 12) | (B(10) << 13) | (T(0x1e8) << 14) | (T(0) << 20) | (B(15) << 8) |
              (m15 << 11) | (m5 << 10));
        /* w2 retains the row[15] byte on the LPDDR4 branch. */
        M(0xbc + delta, 0xffffff7f, (B(15) & 1) << 7);
        W(0xcc + delta, (B(14) << 30) | (B(7) << 31) | (B(11) << 24) | B(12) | 0x60000 |
                            (B(2) << 29) | (B(6) << 12) | (B(8) << 16) | (B(13) << 4) |
                            (B(5) << 8));
        M(0xa00 + delta, 0xffffff00, B(16) | (B(16) << 4));
    }
    return 0;
}
#undef T
#undef P
#undef R
#undef W
#undef B
#undef M

/* electrical */
static const uint8_t data[] = {
#include "param_data.inc"
};
static const uint16_t codes[] = {
#include "electrical_table.inc"
};
static uint32_t word(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static uint32_t divu(uint32_t a, uint32_t b) {
    return b ? a / b : 0;
}
static uint32_t maxu(uint32_t a, uint32_t b) {
    return a > b ? a : b;
}
static uint32_t minu(uint32_t a, uint32_t b) {
    return a < b ? a : b;
}
static uint32_t mr(uint32_t v, unsigned type) {
    if (type == 7) {
        v = minu(maxu(v, 100), 420);
        return v > 300 ? 0x40 | ((v - 220) / 4) : (v - 100) / 4;
    }
    v = minu(maxu(v, 150), 629);
    return v > 449 ? 0x40 | ((v - 329) / 6) : (v - 150) / 6;
}
#define R(o) r[(o) / 4]
#define RD(s, o) io->read(io->ctx, s, o)
#define WR(s, o, v) io->write(io->ctx, s, o, v)
#ifdef DDR_RMW_COMPACT
static __attribute__((noinline, noclone)) void electrical_rmw(const struct electrical_io *io,
                                                              unsigned space, uint32_t off,
                                                              uint32_t mask, uint32_t bits) {
    uint32_t old = io->read(io->ctx, space, off);
    io->write(io->ctx, space, off, (old & mask) | bits);
}
#define RM(s, o, m, v) electrical_rmw(io, (s), (o), (m), (v))
#else
#define RM(s, o, m, v) WR(s, o, (RD(s, o) & (uint32_t)(m)) | (uint32_t)(v))
#endif
static int commit(const struct electrical_io *io) {
    WR(0, 0x10c80, 1);
    for (unsigned i = 0; i < 1000; i++)
        if (RD(0, 0x10c84) & 1)
            return 0;
    return -2;
}
int electrical_lp4(const struct electrical_io *io, uint32_t r[214], unsigned ch, unsigned bank,
                   unsigned mode, unsigned use_saved) {
    if (!io || !r || ch > 3 || bank > 3 || mode > 3 || (R(0x1b4) != 7 && R(0x1b4) != 8))
        return -1;
    unsigned type = R(0x1b4), f = R(0x1b0);
#ifdef DDR_COLD_ONLY
    if (type != 8 || (f != 528 && f != 1848))
        return -1;
#endif
    const uint8_t *e = data + 4 * data[type == 7 ? 0x18 : 0x20];
    const uint8_t *row = data +
                         (f <= 400    ? 0x11710
                          : f <= 613  ? 0x11725
                          : f <= 1066 ? 0x1173a
                                      : 0x1174f) -
                         0x115d0;
    uint32_t a = word(e + 0xc), b = word(e + 0x10), c = word(e + 0x14), d = word(e + 0x18),
             g = word(e + 0x24), z = word(e + 0x28);
    uint32_t selected = f > (d & 0xfff) ? a : b, extra = f > (d & 0xfff) ? c & 255 : 0;
    uint32_t v0 = (divu(240, (selected >> 16) & 255) - 1) & 7,
             v1 = (divu(240, (selected >> 8) & 255) - 1) & 7,
             v2 = (divu(240, selected & 255) - 1) & 7;
    uint32_t term = row[2] ? 0 : (c >> 8) & 1023, drive = (row[2] ? b : a) >> 24,
             bit = (c >> (row[2] ? 27 : 26)) & 1;
    uint32_t hi = f > (g & 0xfff) ? divu(240, maxu((c >> 18) & 255, 40)) : 0;
    if (f > (g & 0xfff) && !((c >> 18) & 255))
        hi = 0;
    uint32_t request = (term ? word(e + 0x2c) : word(e + 0x30)) & 1023;
    if (term && use_saved && R(0x2e8 + ch * 16))
        request = R(0x2e8 + ch * 16);
    request = minu(maxu(request, 166), 699);
    unsigned idx = 0;
    while (idx < 64 && codes[idx] < request)
        idx++;
    R(0x1c4) = v0;
    R(0x1c8) = v1;
    R(0x1cc) = v2;
    R(0x1d0) = term ? divu(240, term) & 7 : 0;
    R(0x2c8 + 4 * ch) = idx;
    uint32_t termcode = R(0x1d0), drivecode = 240 / minu(maxu(drive, 40), 240),
             extracode = extra ? 240 / maxu(extra, 40) : 0;
    if (!mode) {
        RM(1, 0x3c8, 0x08ffffff, 0x80000000u | (v1 << 24) | (v1 << 28));
        RM(1, 0x3d4, 0xffc0c0c0, v2 | (v2 << 3) | (v2 << 8) | (v2 << 11) | (v0 << 16) | (v0 << 19));
        RM(1, 0x3dc, ~0u, 0x073f0000);
        RM(1, 0x3e0, ~0x3838u, (termcode << 3) | (termcode << 11));
        RM(1, 0x3e0, term ? ~0x202u : ~0u, term ? 0 : 0x202);
        RM(1, 0xc, term ? ~0x40000000u : ~0u, term ? 0 : 0x40000000);
        RM(1, 0x3ec, 0xffffc0c0, idx | (idx << 8));
    } else {
        uint32_t m = 4 * mode - 4;
        WR(1, m + 0xd4,
           v2 | (v2 << 3) | (v2 << 6) | (v2 << 9) | (v1 << 12) | (v1 << 15) | (idx << 20) |
               (idx << 26));
        RM(1, m + 0xdc, 0xffc0ffff, (termcode << 16) | (termcode << 19));
        RM(1, m + 0xa00, 0xffc0ffff, (v0 << 16) | (v0 << 19));
        RM(1, 0x3e0, term ? ~0x202u : ~0u, term ? 0 : 0x202);
        RM(1, m + 0xcc, term ? ~0x20000000u : ~0u, term ? 0 : 0x20000000);
    }
    R(0x2d8 + ch * 4) = 0;
    uint32_t saved = use_saved ? R(0x2ec + 16 * ch) : 0;
    uint32_t mr0 = ((f > (g & 0xfff) ? word(e + 0x2c) : word(e + 0x30)) >> 20) & 1023;
    uint32_t mr1 = (f > (d & 0xfff) && saved)
                       ? saved
                       : ((f > (d & 0xfff) ? word(e + 0x2c) : word(e + 0x30)) >> 10) & 1023;
    uint32_t bo = bank << 20;
    WR(0, 0x10c80, 0);
    RM(0, bo + 0x508, 0xffff0000, mr(mr0, type));
    RM(0, bo + 0x50c, 0xffff0000, mr(mr1, type));
    if (commit(io))
        return -2;
    uint32_t upper0 = ((RD(0, bo + 0x504) >> 16) & ~0x39u) | bit | (drivecode << 3);
    uint32_t upper1 = extracode | (hi << 4), upper2 = ((RD(0, bo + 0x50c) >> 16) & ~7u) |
                                                      (((z >> 16) & 7) << 3) |
                                                      (term ? 240 / maxu(term, 40) : 0);
    if (!R(ch * 0x6c + 0x10))
        upper2 |= 0x80;
    WR(0, 0x10c80, 0);
    RM(0, bo + 0x504, 0xffff, upper0 << 16);
    RM(0, bo + 0x508, 0xffff, upper1 << 16);
    RM(0, bo + 0x50c, 0xffff, upper2 << 16);
    return commit(io);
}
#undef R
#undef RD
#undef WR
#undef RM

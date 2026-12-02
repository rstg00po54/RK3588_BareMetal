/* 0x6214, type 7/8 only, ordinary modes 0..2 and bank 0..3.
 * Unsigned 32-bit arithmetic preserves original W-register truncation. */
#include "phy_lp4.h"
#define T(o) t[(o) / 4]
#define P(o) p[(o) / 4]
#define R(o) io->read_phy(io->ctx, (o))
#define W(o, v) io->write_phy(io->ctx, (o), (v))
#define B(i) ((uint32_t)row[i])
#define M(o, mask, bits) W((o), (R(o) & (uint32_t)(mask)) | (uint32_t)(bits))
int phy_lp4(const struct phy_io *io, const uint32_t p[37], const uint32_t t[171],
            const uint8_t row[21], unsigned ranks, unsigned row0, unsigned row1, unsigned mode,
            unsigned bank, unsigned flag)
{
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
    if (mode == 0)
    {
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
    }
    else
    {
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

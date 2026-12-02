/* 53e4..5e34, types 7/8 only, independently structured C. Offset-based write trace. */
#include "controller.h"
#define P(o) p[(o) / 4]
#define T(o) t[(o) / 4]
#define W(o, v)                                                                                    \
    do                                                                                             \
    {                                                                                              \
        out[n++] = (struct ctl_write){(bank << 20) + (o), (v)};                                    \
    } while (0)
static uint32_t mx(uint32_t a, uint32_t b)
{
    return a > b ? a : b;
}
int ctl_pack_lp4(const uint32_t *p, uint32_t *t, uint32_t h_f0, uint32_t h_f4, uint32_t bank,
                 const uint8_t *row, uint32_t initial_5a4, struct ctl_write *out)
{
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
    if (h_f0)
    {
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

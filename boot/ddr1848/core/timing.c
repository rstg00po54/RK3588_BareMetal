/* RK3588 v1.18: d010, d9e4 and d9f0 (type 7/8 dispatch only).
 * Input P and output T are arrays of 32-bit words with vendor byte offsets.
 * Pure arithmetic, no MMIO. Names are reconstructed, not vendor symbols. */
#include <stdint.h>
#include <stddef.h>
#define P(o) p[(o) / 4]
#define T(o) t[(o) / 4]
static uint32_t max(uint32_t a, uint32_t b)
{
    return a > b ? a : b;
}
static uint32_t min(uint32_t a, uint32_t b)
{
    return a < b ? a : b;
}
/* Original AArch64 uses W-register arithmetic (wrap before divide). */
static uint32_t cyc(uint32_t f, uint32_t ns)
{
    return (f * ns + 999u) / 1000u;
}
static uint32_t enc(uint32_t x)
{
    switch (x)
    {
        case 0:
            return 0;
        case 240:
            return 1;
        case 120:
            return 2;
        case 80:
            return 3;
        case 60:
            return 4;
        case 48:
            return 5;
        default:
            return 6;
    }
}
static uint32_t override;
void timing_set_override(uint32_t x)
{
    override = x;
}
int timing_lp4(const uint32_t *p, uint32_t *t, uint32_t type, uint32_t g)
{
    if (!p || !t || P(0x30) > 4)
        return -1; /* host guard, not in vendor */
    uint32_t f = P(0x2c), x = P(0x10) == 8, wide = P(0x34) == 32, flag = P(0x44) != 0, cap = 0;
    for (uint32_t i = 0; i < P(0x30); i++)
    {
        uint32_t j = 1 + 5 * i;
        if (p[j])
        {
            cap = max(cap, p[j + 1]);
            if (p[j] > 1)
                cap = max(cap, p[j + 2]);
        }
    }
    for (unsigned i = 0; i < 171; i++)
        t[i] = 0;
    T(0) = f;
    T(0x1f0) = P(0x34);
    /* d0c4..d414: frequency and override bucket. */
    if (f <= 266 && g <= 4)
    {
        T(0x1e8) = 6;
        T(0x1f4) = 6;
        T(0x1ec) = 4;
        T(0x38) = 8;
        T(0x134) = 4 | wide;
    }
    else if (f <= 533 && g <= 6)
    {
        T(0x138) = 9;
        T(0x1e8) = flag ? 12 : 10;
        T(0x1ec) = 6;
        T(0x1f4) = 2 * (x + 5);
        T(0x38) = 8;
        T(0x134) = 20 | wide;
    }
    else if (f <= 800 && g <= 8)
    {
        T(0x138) = 18;
        T(0x1e8) = 2 * (x + 7 + flag);
        T(0x1f4) = 16;
        T(0x1ec) = 8;
        T(0x38) = 8;
        T(0x134) = 36 | wide;
    }
    else if (f <= 1066 && g <= 10)
    {
        T(0x138) = 27;
        T(0x1e8) = 2 * (x + 10 + flag);
        T(0x1ec) = 10;
        T(0x38) = 8;
        T(0xa8) = 4;
        T(0xac) = 20;
        T(0x1f4) = 2 * (x + 10);
        T(0x134) = 52 | wide;
    }
    else if (f <= 1333 && g <= 12)
    {
        T(0x138) = 36;
        T(0x1e8) = 2 * (x + (flag ? 14 : 12));
        T(0x1ec) = 12;
        T(0x38) = 10;
        T(0xa8) = 4;
        T(0xac) = 22;
        T(0x1f4) = 4 * (x + 6);
        T(0x134) = 68 | wide;
    }
    else if (f <= 1600 && g <= 14)
    {
        T(0x138) = 45;
        T(0x1e8) = 4 * (x + 7 + flag);
        T(0x1ec) = 14;
        T(0x38) = 12;
        T(0xa8) = 6;
        T(0xac) = 24;
        T(0x1f4) = 2 * (x + 15);
        T(0x134) = 84 | wide;
    }
    else if (f <= 1866 && g <= 16)
    {
        T(0x138) = 54;
        T(0x1e8) = 4 * (x + 8 + flag);
        T(0x1ec) = 16;
        T(0x38) = 14;
        T(0xa8) = 6;
        T(0xac) = 26;
        T(0x1f4) = 4 * x + 34;
        T(0x134) = 100 | wide;
    }
    else
    {
        T(0x138) = 63;
        T(0x1e8) = 4 * (x + 9 + flag);
        T(0x1ec) = 18;
        T(0x38) = 16;
        T(0xa8) = 8;
        T(0xac) = 28;
        T(0x1f4) = 4 * (x + 10);
        T(0x134) = 116 | wide;
    }
    /* d108..d510: packed parameter words. */
    uint32_t e = enc(P(0x4c));
    if (e == 0)
        e = 6;
    T(0x13c) = (flag ? 64 : 0) | (P(0x48) ? 128 : 0) | (type != 8) | (e << 3);
    T(0x14c) = (P(0x40) ? enc(P(0x50)) : 0) | (enc(P(0x54)) << 4);
    /* d510..d6b0: common timing arithmetic. */
    T(0x04) = T(0x18) = cyc(f, 200000);
    T(0x08) = cyc(f, 10);
    T(0x0c) = T(0x1c) = cyc(f, 2000000);
    T(0x10) = cyc(f, 5);
    T(0x14) = cyc(f, 2000);
    T(0x20) = cyc(f, 3900);
    T(0x24) = T(0x28) = max(4, cyc(f, 18));
    T(0x2c) = max(4, cyc(f, 21));
    T(0x58) = max(3, cyc(f, 42));
    T(0x3c) = T(0x2c) + T(0x58);
    T(0x40) = T(0x24) + T(0x58);
    T(0x44) = max(4, T(0x08));
    T(0x48) = wide ? 16 : 8;
    T(0x16c) = 4 * T(0x48);
    T(0x30) = max(6, cyc(f, 2 * (x + 9)));
    T(0x4c) = max(8, cyc(f, 2 * (x + 9) - 8));
    T(0x5c) = cyc(f, 40);
    T(0x54) = min(cyc(f, 70200), 9 * T(0x20));
    uint32_t z;
    if (cap > 0x40000000u)
    {
        T(0x170) = cyc(f, 90);
        T(0x64) = cyc(f, 190);
        T(0x60) = cyc(f, 380);
        z = 387;
    }
    else if (cap > 0x20000000u)
    {
        T(0x170) = cyc(f, 90);
        T(0x64) = cyc(f, 140);
        T(0x60) = cyc(f, 280);
        z = 287;
    }
    else if (cap > 0x10000000u)
    {
        T(0x170) = cyc(f, 90);
        T(0x64) = cyc(f, 900);
        T(0x60) = cyc(f, 180);
        z = 187;
    }
    else
    {
        T(0x170) = T(0x64) = cyc(f, 60);
        T(0x60) = cyc(f, 130);
        z = 137;
    }
    /* d6f4..d8e8: common secondary timing calculations. */
    uint32_t h = f >> 1, n = 3 * f, v = (f + 999 + n / 4) / 1000, k = (7 * f + h + 999) / 1000;
    T(0xa4) = T(0x24) + 3;
    T(0x70) = T(0x74) = max(2, (z * f + h + 999) / 1000);
    T(0x68) = h / 1000;
    T(0x184) = T(0x18c) = v;
    T(0x174) = 4;
    T(0x6c) = (n / 5 + n + 999) / 1000;
    T(0x78) = T(0x190) = T(0x1c4) = max(5, k);
    T(0x84) = max(4, k);
    T(0x178) = T(0x180) = T(0x1a0) = T(0x1c0) = max(3, v);
    T(0x17c) = max(3, cyc(f, 15));
    T(0x188) = max(5, T(0x10));
    T(0x194) = T(0x9c) = max(10, cyc(f, 14));
    T(0xa0) = 8;
    T(0x19c) = max(8, cyc(f, 30));
    T(0xc8) = T(0xd4) = (f + 999 + h) / 1000;
    T(0xd0) = T(0xd8) = (h + n + 999) / 1000;
    T(0x198) = cyc(f, 1000);
    T(0x100) = max(3, cyc(f, 50));
    T(0x104) = 40;
    T(0x10c) = 20;
    T(0x108) = T(0x124) = cyc(f, 20);
    T(0x114) = T(0x1a4) = T(0x1b4) = cyc(f, 250);
    T(0x128) = T(0xc8);
    T(0x1a8) = T(0x1b0) = cyc(f, 100);
    T(0x1ac) = cyc(f, 200);
    T(0x1b8) = T(0x1bc) = max(4, k);
    return 0;
}
int timing_dispatch(const uint32_t *p, uint32_t *t)
{
    if (!p || !t)
        return -1;
    uint32_t type = P(0x28);
    if (type != 7 && type != 8)
        return -2;
    return timing_lp4(p, t, type, override);
}

/* Native LPDDR4/4X reconstruction, v1.18 0x1404 and 0x6dc4.
 * R is 0x358 bytes. P is 148 bytes; T 684 bytes. No MMIO.
 * Store native pointer values in R. The template is immutable here. */
#include <stdint.h>
#include <stddef.h>
#include "timing.h"
static const uint8_t data[] = {
#include "param_data.inc"
};
static const uint8_t *at(unsigned off)
{
    return data + off - 0x115d0;
}
static uint32_t word(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
#define P(o) p[(o) / 4]
#define R(o) r[(o) / 4]
#define T(o) t[(o) / 4]
static void base_lp4(uint32_t *p, unsigned freq, unsigned type)
{
    const uint8_t *b = at(0x11700);
    /* 1404: fixed LP4 template type 0x15, rank count 2. */
    P(0) = 21;
    P(4) = 2;
    P(8) = P(12) = 0x80000000u;
    P(0x10) = 16;
    P(0x28) = type;
    P(0x2c) = freq;
    P(0x30) = 1;
    P(0x34) = b[0];
    P(0x38) = b[1];
    P(0x3c) = freq <= 300;
    P(0x40) = freq > 533;
    P(0x50) = freq <= 533 ? 0 : b[3];
    P(0x44) = b[7];
    P(0x48) = b[8];
    P(0x54) = b[4];
    P(0x4c) = b[2];
}
int params_lp4(uint32_t *r, uint32_t *p, uint32_t *t, unsigned freq, unsigned type,
               unsigned preserve)
{
    if (!r || !p || !t || (type != 7 && type != 8))
        return -1;
    if (!preserve)
    {
        for (unsigned ch = 0; ch < 4; ch++)
        {
            static const uint32_t g[] = {2, 11, 3, 1, 1, 0, 17, 17, 0, 0, 0, 0, 0, 0, 0};
            for (unsigned j = 0; j < 15; j++)
                r[ch * 27 + j] = g[j];
        }
        R(0x1b4) = type;
        R(0x1b8) = 4;
        R(0x1bc) = R(0x1c0) = 0;
    }
    R(0x1b0) = freq;
    uintptr_t pp = (uintptr_t)p, tt = (uintptr_t)t;
    R(0x228) = (uint32_t)pp;
    R(0x22c) = (uint32_t)((uint64_t)pp >> 32);
    R(0x230) = (uint32_t)tt;
    R(0x234) = (uint32_t)((uint64_t)tt >> 32);
    for (unsigned i = 0; i < 37; i++)
        p[i] = 0;
    base_lp4(p, freq, type);
    const uint8_t *h = at(0x115d0), *e = h + 4 * h[type == 7 ? 0x18 : 0x20];
    const uint8_t *row = at(freq <= 400    ? 0x11710
                            : freq <= 613  ? 0x11725
                            : freq <= 1066 ? 0x1173a
                                           : 0x1174f);
    P(0x4c) = e[row[2] ? 0x13 : 0xf];
    if (freq > (word(e + 0x18) & 0xfff))
    {
        P(0x40) = 1;
        P(0x50) = e[0x14];
        P(0x58) = R(0) == 1 ? 0 : e[0x2b];
    }
    else
    {
        P(0x40) = P(0x50) = P(0x58) = 0;
    }
    P(0x54) = freq > (word(e + 0x24) & 0xfff) ? (word(e + 0x14) >> 18) & 255 : 0;
    P(0x78) = row[9];
    P(0x80) = row[19];
    P(0x88) = 1;
    P(0x8c) = 0;
    timing_set_override(0);
    int rc = timing_lp4(p, t, type, 0);
    if (rc)
        return rc;
    T(0x1c4) += 2;
    T(0x78) += 2;
    T(0x188) += 2;
    T(0x190) += 2;
    T(0x84) += 2;
    return 0;
}

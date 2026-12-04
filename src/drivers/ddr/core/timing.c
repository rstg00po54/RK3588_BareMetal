#include "internal.h"

/* params */
/* Native LPDDR4/4X reconstruction, v1.18 0x1404 and 0x6dc4.
 * R is 0x358 bytes. P is 148 bytes; T 684 bytes. No MMIO.
 * Store native pointer values in R. The template is immutable here. */
#include <stdint.h>
#include <stddef.h>

#ifndef DDR_TABLE_PARAMS
static const uint8_t data[] = {
#include "param_data.inc"
};
static const uint8_t *at(unsigned off) {
    return data + off - 0x115d0;
}
static uint32_t word(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
#endif
#define P(o) p[(o) / 4]
#define R(o) r[(o) / 4]
#define T(o) t[(o) / 4]
#ifndef DDR_TABLE_PARAMS
static void base_lp4(uint32_t *p, unsigned freq, unsigned type) {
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
#else
#include "ddr_fixed_params.inc"
#endif
int params_lp4(uint32_t *r, uint32_t *p, uint32_t *t, unsigned freq, unsigned type,
               unsigned preserve) {
#if defined(DDR_COLD_ONLY) || defined(DDR_TABLE_PARAMS)
    if (type != 8 || (freq != 528 && freq != 1848)) return -1;
#endif
    if (!r || !p || !t || (type != 7 && type != 8))
        return -1;
    if (!preserve) {
        for (unsigned ch = 0; ch < 4; ch++) {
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
#ifdef DDR_TABLE_PARAMS
    /* 只替换无 MMIO 的纯参数生成；R 几何、指针与动态训练不变。 */
    unsigned profile = freq == 1848;
    for (unsigned i = 0; i < 37; i++)
        p[i] = cold_p[profile][i];
    if (R(0) == 1)
        P(0x58) = cold_single_p58[profile];
    for (unsigned i = 0; i < 171; i++)
        t[i] = 0;
    const uint32_t *table = profile ? cold_t_1848 : cold_t_528;
    unsigned count = profile ? sizeof(cold_t_1848) / sizeof(uint32_t)
                             : sizeof(cold_t_528) / sizeof(uint32_t);
    for (unsigned i = 0; i < count; i++) {
        uint32_t entry = table[i];
        t[entry >> 24] = entry & 0xffffffu;
    }
    timing_set_override(0);
#else
    for (unsigned i = 0; i < 37; i++)
        p[i] = 0;
    base_lp4(p, freq, type);
    const uint8_t *h = at(0x115d0), *e = h + 4 * h[type == 7 ? 0x18 : 0x20];
    const uint8_t *row = at(freq <= 400    ? 0x11710
                            : freq <= 613  ? 0x11725
                            : freq <= 1066 ? 0x1173a
                                           : 0x1174f);
    P(0x4c) = e[row[2] ? 0x13 : 0xf];
    if (freq > (word(e + 0x18) & 0xfff)) {
        P(0x40) = 1;
        P(0x50) = e[0x14];
        P(0x58) = R(0) == 1 ? 0 : e[0x2b];
    } else {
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
#endif
    return 0;
}
#undef P
#undef R
#undef T

/* timing */
/* RK3588 v1.18: d010, d9e4 and d9f0 (type 7/8 dispatch only).
 * Input P and output T are arrays of 32-bit words with vendor byte offsets.
 * Pure arithmetic, no MMIO. Names are reconstructed, not vendor symbols. */
#include <stdint.h>
#include <stddef.h>
#define P(o) p[(o) / 4]
#define T(o) t[(o) / 4]
static uint32_t max(uint32_t a, uint32_t b) {
    return a > b ? a : b;
}
static uint32_t min(uint32_t a, uint32_t b) {
    return a < b ? a : b;
}
/* Original AArch64 uses W-register arithmetic (wrap before divide). */
static uint32_t cyc(uint32_t f, uint32_t ns) {
    return (f * ns + 999u) / 1000u;
}
static uint32_t enc(uint32_t x) {
    switch (x) {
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
void timing_set_override(uint32_t x) {
    override = x;
}
int timing_lp4(const uint32_t *p, uint32_t *t, uint32_t type, uint32_t g) {
#ifdef DDR_COLD_ONLY
    if (type != 8) return -1;
#endif
    if (!p || !t || P(0x30) > 4)
        return -1; /* host guard, not in vendor */
    uint32_t f = P(0x2c), x = P(0x10) == 8, wide = P(0x34) == 32, flag = P(0x44) != 0, cap = 0;
    for (uint32_t i = 0; i < P(0x30); i++) {
        uint32_t j = 1 + 5 * i;
        if (p[j]) {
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
    if (f <= 266 && g <= 4) {
        T(0x1e8) = 6;
        T(0x1f4) = 6;
        T(0x1ec) = 4;
        T(0x38) = 8;
        T(0x134) = 4 | wide;
    } else if (f <= 533 && g <= 6) {
        T(0x138) = 9;
        T(0x1e8) = flag ? 12 : 10;
        T(0x1ec) = 6;
        T(0x1f4) = 2 * (x + 5);
        T(0x38) = 8;
        T(0x134) = 20 | wide;
    } else if (f <= 800 && g <= 8) {
        T(0x138) = 18;
        T(0x1e8) = 2 * (x + 7 + flag);
        T(0x1f4) = 16;
        T(0x1ec) = 8;
        T(0x38) = 8;
        T(0x134) = 36 | wide;
    } else if (f <= 1066 && g <= 10) {
        T(0x138) = 27;
        T(0x1e8) = 2 * (x + 10 + flag);
        T(0x1ec) = 10;
        T(0x38) = 8;
        T(0xa8) = 4;
        T(0xac) = 20;
        T(0x1f4) = 2 * (x + 10);
        T(0x134) = 52 | wide;
    } else if (f <= 1333 && g <= 12) {
        T(0x138) = 36;
        T(0x1e8) = 2 * (x + (flag ? 14 : 12));
        T(0x1ec) = 12;
        T(0x38) = 10;
        T(0xa8) = 4;
        T(0xac) = 22;
        T(0x1f4) = 4 * (x + 6);
        T(0x134) = 68 | wide;
    } else if (f <= 1600 && g <= 14) {
        T(0x138) = 45;
        T(0x1e8) = 4 * (x + 7 + flag);
        T(0x1ec) = 14;
        T(0x38) = 12;
        T(0xa8) = 6;
        T(0xac) = 24;
        T(0x1f4) = 2 * (x + 15);
        T(0x134) = 84 | wide;
    } else if (f <= 1866 && g <= 16) {
        T(0x138) = 54;
        T(0x1e8) = 4 * (x + 8 + flag);
        T(0x1ec) = 16;
        T(0x38) = 14;
        T(0xa8) = 6;
        T(0xac) = 26;
        T(0x1f4) = 4 * x + 34;
        T(0x134) = 100 | wide;
    } else {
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
    if (cap > 0x40000000u) {
        T(0x170) = cyc(f, 90);
        T(0x64) = cyc(f, 190);
        T(0x60) = cyc(f, 380);
        z = 387;
    } else if (cap > 0x20000000u) {
        T(0x170) = cyc(f, 90);
        T(0x64) = cyc(f, 140);
        T(0x60) = cyc(f, 280);
        z = 287;
    } else if (cap > 0x10000000u) {
        T(0x170) = cyc(f, 90);
        T(0x64) = cyc(f, 900);
        T(0x60) = cyc(f, 180);
        z = 187;
    } else {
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
int timing_dispatch(const uint32_t *p, uint32_t *t) {
    if (!p || !t)
        return -1;
    uint32_t type = P(0x28);
    if (type != 7 && type != 8)
        return -2;
    return timing_lp4(p, t, type, override);
}
#undef P
#undef T

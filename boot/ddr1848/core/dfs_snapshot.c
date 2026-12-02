#include "dfs_snapshot.h"
/* 0x7180; raw offsets, without speculative JEDEC names. */
int dfs_phy_snapshot(const dfs_io *io, uint64_t phy, uint32_t ch, uint32_t ranks,
                     uint32_t *record) {
    if (!io || !io->read || !io->write || !record || ch >= 4 || ranks > 2)
        return -1;
    uint32_t *d = record + ch * (0x17c / 4);
#define R(o) io->read(io->ctx, phy + (o))
#define W(o, v) io->write(io->ctx, phy + (o), (v))
#define S(o, v) (d[(o) / 4] = (v))
    for (unsigned i = 0; i < 5; i++)
        S(0x1a4 + 4 * i, R(0xbb0 + 4 * i));
    W(0x10, (R(0x10) & ~7u) | 4u);
    S(0x1c8, R(0x6c));
    W(0x10, R(0x10) & ~7u);
    static const uint16_t src[2][34] = {
        {0xf0,  0xfc,  0x18c, 0x190, 0x19c, 0x1a8, 0x1b4, 0x1c0, 0x1cc, 0x1d8, 0x1e4, 0x574,
         0x580, 0x610, 0x614, 0x620, 0x62c, 0x638, 0x644, 0x650, 0x65c, 0x668, 0x1f0, 0x1fc,
         0x208, 0x214, 0x220, 0x22c, 0x238, 0x244, 0x250, 0x254, 0xdc0, 0xdc4},
        {0x5e4, 0x5f0, 0x76c, 0x770, 0x774, 0x778, 0x77c, 0x780, 0x784, 0x788, 0x78c, 0x764,
         0x768, 0x790, 0x794, 0x798, 0x79c, 0x7a0, 0x7a4, 0x7a8, 0x7ac, 0x7b0, 0x410, 0x41c,
         0x428, 0x434, 0x440, 0x44c, 0x458, 0x464, 0x470, 0x474, 0xdc8, 0xdcc}};
    for (unsigned r = 0; r < ranks; r++) {
        const uint16_t *a = src[r];
        S(0x1b8 + 8 * r, R(a[0]));
        S(0x1bc + 8 * r, R(a[1]));
        for (unsigned i = 0; i < 9; i++)
            S(0x1cc + 0x24 * r + 4 * i, R(a[2 + i]));
        S(0x25c + 8 * r, R(a[11]));
        S(0x260 + 8 * r, R(a[12]));
        for (unsigned i = 0; i < 9; i++)
            S(0x214 + 0x24 * r + 4 * i, R(a[13 + i]));
        for (unsigned i = 0; i < 10; i++)
            S(0x26c + 0x28 * r + 4 * i, R(a[22 + i]));
        /* 74e8..75ac: ten further words, destination is x3+0x28..0x4c. */
        static const uint16_t extra[2][10] = {
            {0x490, 0x49c, 0x4a8, 0x4b4, 0x4c0, 0x4cc, 0x4d8, 0x4e4, 0x4f0, 0x4f4},
            {0x500, 0x50c, 0x518, 0x524, 0x530, 0x53c, 0x548, 0x554, 0x560, 0x564}};
        for (unsigned i = 0; i < 10; i++)
            S(0x2bc + 0x28 * r + 4 * i, R(extra[r][i]));
        S(0x30c + 8 * r, R(a[32]));
        S(0x310 + 8 * r, R(a[33]));
    }
#undef R
#undef W
#undef S
    return 0;
}
/* 8814..88c4: copy only active channels, then mark record complete. */
int dfs_finish_geometry(uint32_t *record, const uint32_t *geometry, const uint32_t active[4]) {
    if (!record || !geometry || !active)
        return -1;
    for (unsigned i = 0; i < 4; i++)
        if (active[i] != 15 && active[i] >= 4)
            return -1;
    for (unsigned i = 0; i < 4; i++) {
        unsigned ch = active[i];
        if (ch == 15)
            continue;
        const uint32_t *s = geometry + 27 * ch;
        uint32_t *d = record + (0x790 + 0x30 * ch) / 4;
        for (unsigned j = 0; j < 11; j++)
            d[j] = s[0x3c / 4 + j];
    }
    record[0] = 0xfead0004u;
    return 0;
}
/* 8574..8710. This reads clock configuration; it does NOT change PLL frequency. */
int dfs_clock_snapshot(const dfs_io *io, uint64_t phy, uint64_t pll, uint64_t cru, uint32_t ref_hz,
                       uint32_t ranks0, uint32_t *record) {
    if (!io || !io->read || !io->write || !record)
        return -1;
#define R(a) io->read(io->ctx, (a))
#define W(a, v) io->write(io->ctx, (a), (v))
    uint32_t sel = R(phy + 0xb8) >> 30;
    uint32_t saved = R(cru + 0x594);
    W(cru + 0x594, 0xc00040);
    uint32_t bank = (R(pll + 0x300) & 1) ? 0x20 : 0;
    uint32_t m = R(pll + bank) & 0x3ff;
    uint32_t s = (R(pll + bank + 4) >> 6) & 7;
    uint32_t p = R(pll + bank + 4) & 0x3f;
    uint32_t frac = R(pll + bank + 8) & 0xffff;
    (void)R(cru + 0x594);
    W(cru + 0x594, (saved & 0xc0) | 0xc00000);
    uint32_t den = p << s, num = (m + frac / 65525u) * (2u * (ref_hz / 1000000u));
    uint32_t freq = den ? (num / den) >> 1 : 0;
    record[1] = freq;
    static const uint32_t tab[11][3] = {
        {0xbf0, 0xbf4, 0xa94},    {0xa3c, 0xa4c, 0xa2c},     {0xa40, 0xa50, 0xa30},
        {0xa44, 0xa54, 0xa34},    {0xa48, 0xa58, 0xa38},     {0xaf4, 0xaf8, 0xadc},
        {0xae4, 0xae8, 0xae0},    {0xbc, 0xc0, 0xffffffff},  {0xc4, 0xc8, 0xffffffff},
        {0xcc, 0xd0, 0xffffffff}, {0xa00, 0xa04, 0xffffffff}};
    for (unsigned i = 0; i < 11; i++) {
        uint32_t *d = record + 2 + 4 * i;
        d[0] = tab[i][0];
        d[1] = tab[i][1];
        d[2] = tab[i][2];
        uint32_t off = tab[i][sel == 1 ? 0 : sel == 2 ? 1 : 2];
        if (off == 0xffffffffu)
            d[3] = 0;
        else {
            d[3] = R(phy + off);
            if (freq > 1065 && (off & ~0x10u) == 0xa48)
                d[3] |= ranks0 == 1 ? 0x400 : 0xc00;
        }
    }
    record[0xb8 / 4] = 0xffffffffu;
    saved = R(cru + 0x594);
    W(cru + 0x594, 0xc00040);
    bank = (R(pll + 0x300) & 1) ? 0x20 : 0;
    for (unsigned i = 0; i < 7; i++)
        record[0xf8 / 4 + i] = R(pll + bank + 4 * i);
    (void)R(cru + 0x594);
    W(cru + 0x594, (saved & 0xc0) | 0xc00000);
#undef R
#undef W
    return 0;
}

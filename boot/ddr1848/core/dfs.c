#include "internal.h"

/* dfs_dispatch */
int dfs_schedule(void *ctx, dfs_train_cb train, dfs_finalize_cb finalize, uint64_t h, uint64_t r,
                 const uint32_t active[4], const uint32_t ranks[4], uint32_t bank, uint32_t slot,
                 uint32_t flag_f8) {
    static const uint32_t masks[] = {0x10, 0x10, 8, 8};
    static const uint32_t args[] = {0x100, 1, 0, 0x201};
    if (!train || !active || !ranks || (flag_f8 == 1 && !finalize))
        return -1;
    for (unsigned i = 0; i < 4; i++)
        if (active[i] != 15 && active[i] >= 4)
            return -1;
    for (unsigned phase = 0; phase < 4; phase++) {
        for (unsigned i = 0; i < 4; i++) {
            uint32_t ch = active[i];
            if (ch == 15)
                continue;
            /* Vendor disregards the callback return in this specific slice. */
            (void)train(ctx, h, ch, ranks[ch] == 2 ? 3 : 0, r, bank, slot, masks[phase], 1,
                        args[phase]);
        }
    }
    if (flag_f8 == 1)
        (void)finalize(ctx, r);
    return 0;
}


/* dfs_finish */
int dfs_save_training_tail(const dfs_io *io, const uint64_t phy[4], const uint32_t active[4],
                           const uint32_t work[214], unsigned bank, uint32_t records[4][532]) {
    if (!io || !io->read || !io->write || !phy || !active || !work || !records || bank > 3 ||
        !phy[0])
        return -2;
    unsigned used = 0;
    for (unsigned i = 0; i < 4; i++) {
        unsigned c = active[i];
        if (c == 15)
            continue;
        if (c > 3 || (used & (1u << c)) || !phy[c] || work[27 * c] > 2)
            return -2;
        used |= 1u << c;
    }
    if (!used)
        return -2;
    uint32_t *d = records[bank];
    d[0x124 / 4] = io->read(io->ctx, phy[0] + 4) & 0x400000;
    d[0x128 / 4] = work[0x244 / 4];
    for (unsigned i = 0; i < 4; i++)
        d[0x140 / 4 + i] = work[0x1c4 / 4 + i];
    for (unsigned i = 0; i < 20; i++)
        d[0x150 / 4 + i] = work[0x1d4 / 4 + i];
    for (unsigned i = 0; i < 4; i++) {
        unsigned c = active[i];
        if (c == 15)
            continue;
        d[0x114 / 4 + c] = (work[0x2c8 / 4 + c] & 255u) | ((work[0x2d8 / 4 + c] & 255u) << 8);
        if (!bank)
            for (unsigned j = 0; j < 4; j++)
                records[j][(0x1a0 + 0x17c * c) / 4] = io->read(io->ctx, phy[c] + 0xb4) >> 21;
        int rc = dfs_phy_snapshot(io, phy[c], c, work[27 * c], d);
        if (rc)
            return rc;
    }
    return 0;
}
int dfs_finalize_record(const dfs_io *io, const uint64_t phy[4], uint64_t pll0, uint64_t cru,
                        uint32_t ref_hz, const uint32_t active[4], const uint32_t work[214],
                        unsigned bank, uint32_t records[4][532]) {
    if (!io || !io->read || !io->write || !phy || !active || !work || !records || bank > 3 ||
        !phy[0] || !pll0 || !cru || !ref_hz)
        return -2;
    unsigned used = 0;
    for (unsigned i = 0; i < 4; i++) {
        unsigned c = active[i];
        if (c == 15)
            continue;
        if (c > 3 || (used & (1u << c)) || !phy[c] || work[27 * c] > 2)
            return -2;
        used |= 1u << c;
    }
    if (!used)
        return -2;
    int rc = dfs_clock_snapshot(io, phy[0], pll0, cru, ref_hz, work[0], records[bank]);
    if (rc)
        return rc;
    rc = dfs_save_training_tail(io, phy, active, work, bank, records);
    if (rc)
        return rc;
    return dfs_finish_geometry(records[bank], work, active);
}


/* dfs_prepare */
#define R(a) io->read(io->ctx, (a))
#define W(a, v) io->write(io->ctx, (a), (v))
#define Q(a) io->read64(io->ctx, (a))
#define CALL(fn, a, b, c, d, e, f)                                                                 \
    do {                                                                                           \
        const uint64_t args[6] = {(a), (b), (c), (d), (e), (f)};                                   \
        if (io->helper(io->ctx, (fn), args, &ret) < 0)                                             \
            return -3;                                                                             \
    } while (0)
static int valid(const dfs_prepare_io *io, const dfs_prepare_mem *m) {
    return io && m && io->read && io->write && io->read64 && io->helper && m->h && m->active_r &&
           m->work_r && m->p && m->t && m->active_r != m->work_r;
}
int dfs_prepare_global(const dfs_prepare_io *io, const dfs_prepare_mem *m, uint32_t freq,
                       uint32_t bank, dfs_prepare_plan *out) {
    if (!valid(io, m) || !out || bank > 3 || !freq)
        return -2;
    uint64_t h = m->h, r = m->work_r, ret = 0;
    uint32_t type = R(m->active_r + 0x1b4);
    if (type != 7 && type != 8)
        return -2;
    uint64_t k = Q(h + 0x10), phy = Q(h + 8);
    unsigned pll = (R(k + 0x300) & 1) ^ 1, old = R(phy + 0xb8) >> 30, sel = 0;
    if (bank) {
        if (old == 3)
            return -4;
        sel = old == 1 ? 2 : 1;
    }
    CALL(0xa0c, r, 0, 0x358, 0, 0, 0);
    CALL(0x6dc4, r, m->p, m->t, freq, type, 0);
    CALL(0xa28, r + 0x2e8, m->active_r + 0x2e8, 0x40, 0, 0, 0);
    CALL(0xa28, r + 0x328, m->active_r + 0x328, 0x20, 0, 0, 0);
    unsigned f = R(Q(r + 0x228) + 0x2c);
    unsigned t = R(r + 0x1b4);
    CALL(0x3228, t, f, 0, 0, 0, 0);
    *out = (dfs_prepare_plan){freq, type, bank, sel, pll, ret};
    return 0;
}
int dfs_prepare_channel(const dfs_prepare_io *io, const dfs_prepare_mem *m,
                        const dfs_prepare_plan *p, unsigned slot, dfs_transition_cfg *out,
                        uint32_t *saved_phy) {
    if (!valid(io, m) || !p || !out || !saved_phy || slot > 3 || p->bank > 3 || p->selector > 2 ||
        p->pllbank > 1 || (p->type != 7 && p->type != 8) || !p->row)
        return -2;
    uint64_t h = m->h, r = m->work_r, ret = 0;
    unsigned ch = R(h + 0xd8 + 4 * slot);
    if (ch == 15)
        return 1;
    if (ch > 3)
        return -2;
    uint64_t base = h + 32 * ch, b = Q(base), phy = Q(base + 8), f = (uint64_t)p->bank << 20;
    W(phy + 4, R(phy + 4) & ~8u);
    CALL(0x1b64, 1, ch, 1, 3, 0, 0);
    CALL(0x1b64, 2, ch, 1, 3, 0, 0);
    W(phy + 0xb8, R(phy + 0xb8) & ~0x2000u);
    CALL(0x17bc, h, ch, p->pllbank, 2u * R(r + 0x1b0), 0, 0);
    uint64_t g = slot * 0x6c;
    W(r + g, R(m->active_r + g));
    W(r + g + 12, R(m->active_r + g + 12));
    unsigned type = R(r + 0x1b4);
    if (type != 7 && type != 8)
        return -2;
    W(b + 0x10c80, 0);
    CALL(0x53e4, h, ch, r, p->bank, 0, 0);
    unsigned e = R(h + 0xe8), l = R(h + 0xec) & 31;
    W(b + f + 0xd0c,
      (R(b + f + 0xd0c) & 0xff00ffe0u) | ((p->bank == 1 && !e ? 0x60 : e & 255) << 16) | l);
    CALL(0x2730, b, 0, 0, 0, 0, 0);
    CALL(0x6180, h, ch, r, p->selector, 0, 0);
    CALL(0x6214, h, ch, r, p->selector, p->bank, 1);
    unsigned mr = R(b + f + 0x504) & 0xff3fu;
    CALL(0x2290, b, 3, 13, mr | (0x80u >> p->pllbank), 0, 0);
    W(phy + 0xa84, (R(phy + 0xa84) & ~255u) | (p->pllbank * 0xc0u) | mr);
    CALL(0x32a0, h, ch, r, p->bank, p->selector, 1);
    CALL(0x6b34, b, p->bank, type, 0, 0, 0);
    CALL(0xc6ec, h, ch, r, 0, 0, 0);
    CALL(0x2748, b, p->bank, m->active_r + ch * 0x6c, p->type, p->freq, 0);
    CALL(0xccb4, h, ch, r, 0, 0, 0);
    uint64_t grf = Q(h + (ch < 2 ? 0xc8 : 0xd0)), k = Q(base + 16);
    *saved_phy = R(phy + (p->selector == 1 ? 0xaf4 : p->selector == 2 ? 0xaf8 : 0xadc));
    /* Row is in original image SRAM. Aligned read and byte extraction. */
    unsigned row1 = (R(p->row & ~3ull) >> (((p->row + 1) & 3) * 8)) & 255u;
    if ((p->row & 3) == 3)
        row1 = R(p->row + 1) & 255u;
    if (row1 > 1)
        return -2;
    *out = (dfs_transition_cfg){b, phy, k, grf, ch, p->bank, p->selector, p->pllbank, row1};
    return 0;
}
int dfs_switch_pretraining(const dfs_prepare_io *io, const dfs_prepare_mem *m,
                           void (*delay)(void *, uint32_t), uint32_t freq, uint32_t bank,
                           unsigned polls, dfs_prepare_plan *plan, dfs_pretrain_result *res) {
    if (!valid(io, m) || !delay || !polls || !plan || !res)
        return -2;
    *res = (dfs_pretrain_result){0, 15, 0};
    unsigned used = 0;
    for (unsigned i = 0; i < 4; i++) {
        unsigned ch = R(m->h + 0xd8 + 4 * i);
        if (ch == 15)
            continue;
        if (ch > 3 || (used & (1u << ch))) {
            res->error = -2;
            return -2;
        }
        used |= 1u << ch;
    }
    if (!used) {
        res->error = -2;
        return -2;
    }
    int rc = dfs_prepare_global(io, m, freq, bank, plan);
    if (rc) {
        res->error = rc;
        return rc;
    }
    const dfs_transition_io tr = {io->ctx, io->read, io->write, delay, 0};
    for (unsigned i = 0; i < 4; i++) {
        dfs_transition_cfg q;
        uint32_t saved;
        rc = dfs_prepare_channel(io, m, plan, i, &q, &saved);
        if (rc == 1)
            continue;
        if (rc) {
            *res = (dfs_pretrain_result){1, i, rc};
            return rc;
        }
        rc = dfs_transition_direct(&tr, &q, polls);
        if (rc) {
            *res = (dfs_pretrain_result){2, i, rc};
            return rc;
        }
    }
    *res = (dfs_pretrain_result){3, 15, 0};
    return 0;
}
#undef R
#undef W
#undef Q
#undef CALL

/* dfs_snapshot */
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
#undef R
#undef W
#undef S

/* dfs_training */
int dfs_training_checked(struct dfs_training_channel channels[4], const uint32_t active[4],
                         unsigned freq, unsigned mode, unsigned bank, unsigned polls,
                         struct dfs_training_result *result) {
    static const unsigned masks[] = {16, 16, 8, 8}, args[] = {0x100, 1, 0, 0x201};
    unsigned used = 0;
    if (!channels || !active || !result || freq <= 1065 || mode > 3 || bank > 3 || !polls)
        return -3;
    *result = (struct dfs_training_result){0, 15, 0};
    for (unsigned i = 0; i < 4; i++) {
        unsigned ch = active[i];
        if (ch == 15)
            continue;
        if (ch >= 4 || (used & (1u << ch)) || channels[ch].rank_count < 1 ||
            channels[ch].rank_count > 2 || channels[ch].state.stage || !channels[ch].io.read ||
            !channels[ch].io.write || !channels[ch].io.delay)
            return -3;
        used |= 1u << ch;
    }
    if (!used)
        return -3;
    for (unsigned p = 0; p < 4; p++)
        for (unsigned i = 0; i < 4; i++) {
            unsigned ch = active[i];
            if (ch == 15)
                continue;
            struct dfs_training_channel *c = &channels[ch];
            int rc = training_high_async(&c->io, freq, c->rank_count == 2 ? 3 : 0, mode, bank,
                                         masks[p], args[p], polls, 1, c->stored, &c->state);
            if (rc) {
                *result = (struct dfs_training_result){p, ch, rc};
                return rc;
            }
        }
    result->phase = 4;
    return 0;
}


/* dfs_transition */
#define R(a) io->read(io->ctx, (a))
#define W(a, v) io->write(io->ctx, (a), (v))
#define SET(a, m) W(a, R(a) | (m))
#define CLR(a, m) W(a, R(a) & ~(uint32_t)(m))
#define CALL(fn, a, b, c, d)                                                                       \
    do {                                                                                           \
        const uint64_t args[4] = {(a), (b), (c), (d)};                                             \
        if (io->helper(io->ctx, (fn), args, &ret) < 0)                                             \
            return -3;                                                                             \
    } while (0)
#define COMMIT() CALL(0x2730, B, 0, 0, 0)
#define WAIT(a, m, v)                                                                              \
    do {                                                                                           \
        unsigned n = polls;                                                                        \
        while ((R(a) & (m)) != (v)) {                                                              \
            if (--n == 0)                                                                          \
                return -1;                                                                         \
        }                                                                                          \
    } while (0)
int dfs_transition_lp4(const dfs_transition_io *io, const dfs_transition_cfg *q, unsigned polls) {
    if (!io || !q || !io->read || !io->write || !io->delay || !io->helper || !polls || q->ch > 3 ||
        q->bank > 3 || q->selector > 2 || q->pllbank > 1 || q->row_byte1 > 1)
        return -2;
    uint64_t B = q->ctl, C = B + 0x10000, A = B + 0x20000, P = q->phy,
             G = q->grf + 4 * (0x4c + (q->ch & 1)), F = (uint64_t)q->bank << 20, K = q->phycru;
    uint32_t ret = 0, gate, pwr = 0, keep508, keep518, keepa80, keep184, keep500, keep15, mr;
    CLR(A + 0x90, 1);
    WAIT(A + 0x114, 0x10001, 0);
    CALL(0xcb2c, B, 0, 0, 0);
    gate = ret;
    SET(C + 0xb84, 2);
    WAIT(C + 0xb88, 0x36000000, 0x36000000);
    if (R(C + 0x100) & 1) {
        if (R(C + 0x200) & 0x100) {
            CLR(C + 0x100, 1);
            pwr = 1;
        } else {
            SET(C + 0x100, 4);
            pwr = 2;
        }
    }
    W(C + 0xc80, 0);
    keep508 = R(C + 0x508) >> 31;
    if (!keep508)
        SET(C + 0x508, 0x80000000u);
    COMMIT();
    SET(C + 0xb8c, 0x20000);
    WAIT(C + 0xb90, 0x20000, 0);
    W(C + 0xc80, 0);
    keep518 = R(C + 0x518) & 1;
    if (keep518)
        CLR(C + 0x518, 1);
    COMMIT();
    keepa80 = R(B + F + 0xa80) & 1;
    if (keepa80)
        CLR(B + F + 0xa80, 1);
    W(C + 0xc80, 0);
    keep184 = R(C + 0x184);
    CLR(C + 0x184, 1);
    COMMIT();
    WAIT(C + 0x14, 7, 1);
    keep500 = R(C + 0x500);
    W(C + 0x500, 0);
    WAIT(C + 0x514, 6, 0);
    CLR(C + 0x180, 0x200);
    SET(C + 0x180, 0x800);
    WAIT(C + 0x14, 7, 3);
    WAIT(C + 0x14, 0x30, 0x20);
    SET(C + 0xb84, 1);
    WAIT(C + 0xb88, 0x30000000, 0x30000000);
    W(C + 0xc80, 0);
    CLR(C + 0x510, 1);
    COMMIT();
    keep15 = (R(C + 0x508) >> 15) & 1;
    if (keep15) {
        W(C + 0xc80, 0);
        CLR(C + 0x508, 0x8000);
        COMMIT();
    }
    W(P + 0xb8, (R(P + 0xb8) & 0x3fffffffu) | (q->selector << 30));
    CLR(P + 0xe04, 0x80000000u);
    W(C + 0xc80, 0);
    SET(C + 0x510, 0x20);
    COMMIT();
    WAIT(C + 0x514, 1, 0);
    W(G, 0x80000);
    W(K + 0xa00, 0x20002);
    W(G, 0x30000 | q->selector);
    W(K + 0x300, 0x10000 | q->pllbank);
    W(K + 0xa00, 0x20000);
    W(G, 0x80008);
    W(C + 0xc80, 0);
    W(C + 8, (R(C + 8) & ~3u) | q->bank);
    COMMIT();
    SET(C + 0x208, 0x10);
    CLR(C + 0x208, 0x10);
    W(C + 0xc80, 0);
    CLR(C + 0x510, 0x20);
    COMMIT();
    if (keep15) {
        W(C + 0xc80, 0);
        SET(C + 0x508, 0x8000);
        COMMIT();
    }
    WAIT(C + 0x514, 1, 1);
    SET(P + 0xe04, 0x80000000u);
    W(C + 0xc80, 0);
    SET(C + 0x510, 1);
    COMMIT();
    CLR(C + 0x180, 0x800);
    {
        unsigned n = polls;
        while ((R(C + 0x14) & 7) == 3) {
            if (--n == 0)
                return -1;
        }
    }
    W(C + 0x500, keep500);
    CLR(C + 0xb84, 1);
    mr = (R(B + F + 0x504) & 0xff7f) | (q->pllbank << 7) | (q->pllbank << 6);
    CALL(0x2290, B, 3, 13, mr | 8);
    io->delay(io->ctx, 1);
    CALL(0x2290, B, 3, 13, mr);
    CLR(C + 0xb84, 2);
    if (pwr == 1) {
        SET(C + 0x100, 1);
        SET(C + 0x100, 4);
    }
    if (pwr)
        CLR(C + 0x100, 4);
    if (!keep508) {
        W(C + 0xc80, 0);
        CLR(C + 0x508, 0x80000000u);
        COMMIT();
    }
    W(C + 0xc80, 0);
    if (keep518)
        SET(C + 0x518, 1);
    COMMIT();
    if (keepa80)
        SET(B + F + 0xa80, 1);
    W(C + 0xc80, 0);
    W(C + 0x184, keep184);
    COMMIT();
    CALL(0xcb5c, B, gate, 0, 0);
    SET(A + 0x90, 1);
    W(G, 0x200020);
    W(G, 0x100010);
    W(P + 0xb0, (R(P + 0xb0) & ~0x20u) | (q->row_byte1 << 5));
    CLR(P + 0xb0, 0x40);
    SET(P + 0xb0, 0x40);
    WAIT(P + 0xb4, 0x40000, 0x40000);
    W(G, 0x100000);
    W(G, 0x200000);
    return 0;
}
/* Direct helper backend, kept separate so the outer hook trace remains testable. */
struct direct_ctx {
    const dfs_transition_io *parent;
    unsigned polls;
};
static uint32_t direct_r(void *v, uint64_t a) {
    struct direct_ctx *d = v;
    return d->parent->read(d->parent->ctx, a);
}
static void direct_w(void *v, uint64_t a, uint32_t x) {
    struct direct_ctx *d = v;
    d->parent->write(d->parent->ctx, a, x);
}
static void direct_d(void *v, uint32_t x) {
    struct direct_ctx *d = v;
    d->parent->delay(d->parent->ctx, x);
}
static int direct_wait(void *v, uint64_t a, uint32_t mask, uint32_t want) {
    struct direct_ctx *d = v;
    unsigned n = d->polls;
    while (n--)
        if ((direct_r(v, a) & mask) == want)
            return 0;
    return -1;
}
static int direct_h(void *v, uint32_t fn, const uint64_t a[4], uint32_t *out) {
    uint64_t b = a[0], c = b + 0x10000, d = b + 0x20000;
    *out = 0;
    switch (fn) {
        case 0xcb2c:
            if (direct_r(v, d + 0xe0) & 1) {
                direct_w(v, d + 0xe0, direct_r(v, d + 0xe0) & ~1u);
                if (direct_wait(v, d + 0xe4, 1, 0))
                    return -1;
                *out = 1;
            }
            return 0;
        case 0xcb5c:
            if (a[1] == 1)
                direct_w(v, d + 0xe0, direct_r(v, d + 0xe0) | 1);
            return 0;
        case 0x2730:
            direct_w(v, c + 0xc80, 1);
            return direct_wait(v, c + 0xc84, 1, 1);
        case 0x2290:
            if (direct_wait(v, c + 0x90, 1, 0))
                return -1;
            direct_w(v, c + 0x80, (uint32_t)a[1] << 4);
            direct_w(v, c + 0x84, ((uint32_t)a[2] << 8) | ((uint32_t)a[3] & 255));
            direct_w(v, c + 0x80, direct_r(v, c + 0x80) | 0x80000000u);
            if (direct_wait(v, c + 0x80, 0x80000000u, 0))
                return -1;
            return direct_wait(v, c + 0x90, 1, 0);
        default:
            return -1;
    }
}
int dfs_transition_direct(const dfs_transition_io *io, const dfs_transition_cfg *q,
                          unsigned polls) {
    if (!io || !io->read || !io->write || !io->delay || !polls)
        return -2;
    struct direct_ctx d = {io, polls};
    dfs_transition_io a = {&d, direct_r, direct_w, direct_d, direct_h};
    return dfs_transition_lp4(&a, q, polls);
}
#undef R
#undef W
#undef SET
#undef CLR
#undef CALL
#undef COMMIT
#undef WAIT

/* ctl_init */
#define P(o) p[(o) / 4]
#define T(o) t[(o) / 4]
static uint32_t read_trace(const struct ctl_write *seed, unsigned seeds,
                           const struct ctl_write *out, unsigned n, uint32_t o) {
    while (n) {
        --n;
        if (out[n].offset == o)
            return out[n].value;
    }
    while (seeds) {
        --seeds;
        if (seed[seeds].offset == o)
            return seed[seeds].value;
    }
    return 0;
}
#define RD(o) read_trace(seed, seeds, out, (unsigned)n, (o))
#define W(o, v)                                                                                    \
    do {                                                                                           \
        uint32_t val = (v);                                                                        \
        out[n++] = (struct ctl_write){(o), val};                                                   \
    } while (0)
#define RMW(o, m, v) W((o), (RD(o) & (m)) | (v))
#define CW(o, v) W(0x10000u + (o), (v))
#define CRMW(o, m, v) RMW(0x10000u + (o), (m), (v))
static uint32_t q(uint32_t x, uint32_t d) {
    return ((d ? x / d : 0) + 1023u) / 1024u + 1u;
}
int ctl_init_lp4(const uint32_t *p, uint32_t *t, uint32_t h0, uint32_t h4, uint32_t freq,
                 uint32_t ranks, uint32_t geom_c, uint32_t geom10, uint32_t mode, uint32_t header14,
                 const uint8_t *row, const struct ctl_write *seed, unsigned seeds,
                 struct ctl_write *out) {
    if (!p || !t || !row || !out || (!seed && seeds) || (P(0x28) != 7 && P(0x28) != 8))
        return -1;
    int n = 0;
    uint32_t initial = RD(0x5a4);
    n = ctl_pack_lp4(p, t, h0, h4, 0, row, initial, out);
    if (n < 0)
        return n;
    if (!mode || !geom10)
        CRMW(0x280, ~0u, 0x20000000u);
    uint32_t m = (ranks == 2 ? 0x03000000u : 0x01000000u) | (P(0x34) == 16 ? 0x80000u : 0x40000u) |
                 (!geom_c ? 0x1000u : 0) | 2u;
    CW(0, m);
    CW(0x200, h4 ? 0x136u : 0u);
    CW(0x288, 1);
    CW(0x508, 0x80008000u);
    CW(0xc94, (P(0x44) ? 5u : 1u) | (P(0x48) ? 2u : 0));
    uint32_t d = freq / 24u;
    CW(0xd00, (q(T(0x14), d) << 16) | q(T(0xc), d));
    CW(0xd04, q(T(0x18), d) << 16);
    CRMW(0x380, ~4u, ((header14 >> 3) & 1u) << 2);
    CRMW(0x394, 0xcfffffffu, 0);
    CRMW(0xc90, 0xff000fffu, 0xf000);
    CRMW(0x184, ~0u, 1);
    CRMW(0x500, 0xffeefeeeu, 0x00100011u);
    CW(0x18c, 0);
    CRMW(0x510, ~0u, 4);
    if (h0) {
        CW(0x104, 1);
        CW(0x108, 1);
        CRMW(0x118, ~1u, 0);
    }
    CRMW(0x518, ~0u, 1);
    for (uint32_t bank = 0; bank < 4; ++bank)
        RMW((bank << 20) + 0x804, 0xfff00000u, 0xf0000u);
    CRMW(0x510, ~0u, 4);
    return n;
}
#undef P
#undef T
#undef RD
#undef W
#undef RMW
#undef CW
#undef CRMW

/* ddr_record */
#define R(a) s->base->read(s->base->ctx, (a))
#define Q(a) s->base->read64(s->base->ctx, (a))
#define W(a, v) s->base->write(s->base->ctx, (a), (v))
static void le64(uint8_t *b, unsigned off, uint64_t v) {
    for (unsigned i = 0; i < 8; i++)
        b[off + i] = (uint8_t)(v >> (8 * i));
}
int main_ddr_record_4g(dfs_native *s, uint64_t h, uint64_t r, unsigned flag, uint8_t *out,
                       unsigned size) {
    if (!s || !s->base || !s->base->read || !s->base->read64 || !s->base->write || !h || !r ||
        !out || size < DDR_RECORD_SIZE || flag > 1)
        return -1;
    if (Q(h + 0x98) != 0xfd586000ull)
        return -1;
    uint32_t type = R(r + 0x1b4), rank = R(r), dual = rank == 2;
    if ((type != 7 && type != 8) || (rank != 1 && rank != 2))
        return -1;
    uint64_t aux[4];
    for (unsigned ch = 0; ch < 4; ch++) {
        uint32_t g[27];
        for (unsigned i = 0; i < 27; i++)
            g[i] = R(r + 108 * ch + 4 * i);
        aux[ch] = Q(h + 32 * ch + 24);
        if (R(h + 0xd8 + 4 * ch) != ch || aux[ch] != 0xfe000000ull + ch * 0x2000ull ||
            g[0] != rank || g[1] != 10 || g[2] != 3 || g[3] != 1 || g[4] != 1 || g[5] != 0 ||
            g[6] != (dual ? 15u : 16u) || g[7] != (dual ? 15u : 0u) || g[14] != (dual ? 4u : 0u) ||
            rank_capacity(g, 15, type) != 0x40000000ull)
            return -1;
    }
    uint32_t v0 = R(0xfd586300), v1 = R(0xfd586300);
    uint32_t expected = dual ? 0x2421 : 0x2021;
    if (v0 != expected || v1 != expected)
        return -2;
    for (unsigned i = 0; i < DDR_RECORD_SIZE; i++)
        out[i] = 0;
    le64(out, 0, flag ? 2 : 1);
    if (flag) {
        if (dual)
            for (unsigned ch = 0; ch < 4; ch++)
                W(aux[ch] + 0xc, 0x1010);
        le64(out, 0x10, 0x1f0000000ull);
        le64(out, 0x18, 0xf0000000ull);
        le64(out, 0x20, 0x10000000ull);
    } else
        le64(out, 0x10, 0xf0000000ull);
    le64(out, 0xa8, 2);
    return 0;
}
#undef R
#undef Q
#undef W

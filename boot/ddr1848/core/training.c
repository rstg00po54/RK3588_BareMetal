#include "internal.h"

/* training_cold */
#define CT 0u
#define PH 1u
#define RD(s, o) io->read(io->ctx, (s), (o))
#define WR(s, o, v) io->write(io->ctx, (s), (o), (v))
#ifdef DDR_RMW_COMPACT
static __attribute__((noinline, noclone)) void cold_rmw(const struct cold_io *io, unsigned space, uint32_t off, uint32_t mask, uint32_t bits) {
    uint32_t old = io->read(io->ctx, space, off);
    io->write(io->ctx, space, off, (old & mask) | bits);
}
#define RM(s, o, k, v) cold_rmw(io, (s), (o), (k), (v))
#else
#define RM(s, o, k, v) WR(s, o, (RD(s, o) & (uint32_t)(k)) | (uint32_t)(v))
#endif
#define C(o) (0x10000u + (o))
static unsigned prepare(const struct cold_io *io) {
    unsigned changed = !(RD(CT, C(0x280)) & 0x80000000u);
    if (changed)
        RM(CT, C(0x280), ~0u, 0x80000000u);
    RM(CT, C(0x208), ~0u, 1);
    WR(CT, C(0x208), RD(CT, C(0x208)) ^ 16u);
    RM(PH, 4, ~0x400000u, 0);
    RM(PH, 0x50, ~0x10000000u, 0);
    RM(PH, 0xb0, ~0u, 0x800000u);
    RM(PH, 8, 0xf80fffffu, 0x800000u);
    return changed;
}
static void finish(const struct cold_io *io, unsigned changed) {
    RM(PH, 0xb0, ~0x800000u, 0);
    RM(PH, 0x160, ~1u, 0);
    RM(PH, 0x50, ~0u, 0x1000000u);
    io->delay(io->ctx, 1);
    RM(PH, 0x50, ~0x1000000u, 0);
    if (changed)
        RM(CT, C(0x280), 0x7fffffffu, 0);
    RM(CT, C(0x208), ~1u, 0);
    WR(CT, C(0x208), RD(CT, C(0x208)) ^ 16u);
}
static int wait(const struct cold_io *io, uint32_t off, uint32_t mask, uint32_t expect,
                unsigned polls) {
    while (polls--)
        if ((RD(CT, C(off)) & mask) == expect)
            return 0;
    return -3;
}
static int dfi(const struct cold_io *io, uint32_t field, unsigned polls) {
    WR(CT, C(0xc80), 0);
    RM(CT, 0x580, 0xffc0ffffu, field << 16);
    WR(CT, C(0xc80), 1);
    return wait(io, 0xc84, 1, 1, polls);
}
static int mr12(const struct cold_io *io, unsigned polls, uint32_t *value) {
    WR(CT, C(0x80), 0x01000030);
    if (wait(io, 0x90, 1, 0, polls))
        return -3;
    WR(CT, C(0x80), 0x11);
    WR(CT, C(0x84), 0xc00);
    RM(CT, C(0x80), ~0u, 0x80000000u);
    if (wait(io, 0x80, 0x80000000u, 0, polls) || wait(io, 0x90, 0x10000, 0x10000, polls))
        return -3;
    *value = RD(CT, C(0x94)) & 255;
    return 0;
}
static int valid(const struct cold_io *io, unsigned polls) {
    return io && io->read && io->write && io->delay && polls;
}
int cold_mr12_scan(const struct cold_io *io, unsigned polls, unsigned recheck, uint32_t *chosen) {
    if (!valid(io, polls) || !chosen)
        return -2;
    unsigned changed = prepare(io);
    uint32_t base = RD(PH, 0) & 63u, mask = 0;
    for (unsigned d = (base & 1) ? 1 : 2; d <= 18; d += 2) {
        RM(PH, 0xa2c, 0xfffff83fu, d << 6);
        uint32_t expect = RD(CT, 0x508) & 65535u, val;
        if (dfi(io, base - 3u + d, polls) || mr12(io, polls, &val))
            return -3;
        if (val == expect)
            mask |= 1u << d;
    }
    int d = training_select(base, mask);
    if (d < 0)
        return -1;
    RM(PH, 0xa2c, 0xfffff83fu, (uint32_t)d << 6);
    RM(PH, 0x688, 0xfffffe1fu, 0x100);
    if (dfi(io, base - 3u + (uint32_t)d, polls))
        return -3;
    /* Optional stronger check: re-read MR12 at selected sample. Not vendor behavior. */
    if (recheck) {
        uint32_t expected = RD(CT, 0x508) & 65535u, v;
        if (mr12(io, polls, &v))
            return -3;
        if (v != expected)
            return -4;
    }
    *chosen = (uint32_t)d;
    finish(io, changed);
    return 0;
}
static uint32_t rdphy(void *x, uint32_t o) {
    const struct cold_io *io = x;
    return RD(PH, o);
}
static void wrphy(void *x, uint32_t o, uint32_t v) {
    const struct cold_io *io = x;
    WR(PH, o, v);
}
static void delayphy(void *x, uint32_t us) {
    const struct cold_io *io = x;
    io->delay(io->ctx, us);
}
int cold_mode8(const struct cold_io *io, unsigned rank, unsigned polls) {
    if (!valid(io, polls) || (rank != 0 && rank != 1 && rank != 3))
        return -2;
    unsigned changed = prepare(io);
    struct training_io p = {(void *)io, rdphy, wrphy};
    /* At <=532 MHz, 4530..453c bypass rank1, normalize selector3 to 0. */
    if (RD(PH, 0xb8) >> 30)
        return -2;
    (void)RD(PH, 4);
    if (rank == 1) {
        finish(io, changed);
        return 0;
    }
    int r = training_mode8_after_dispatch(&p, delayphy, 0, polls);
    if (r)
        return r == -5 ? -1 : r;
    finish(io, changed);
    return 0;
}
#undef CT
#undef PH
#undef RD
#undef WR
#undef RM
#undef C

/* training_mode8 */
#define RD(o) io->read(io->ctx, (o))
#define WR(o, v) io->write(io->ctx, (o), (v))
#ifdef DDR_RMW_COMPACT
static __attribute__((noinline, noclone)) void training_rmw(const struct training_io *io, uint32_t off, uint32_t mask, uint32_t bits) {
    uint32_t old = io->read(io->ctx, off);
    io->write(io->ctx, off, (old & mask) | bits);
}
#define RM(o, m, v) training_rmw(io, (o), (m), (v))
#else
#define RM(o, m, v) WR(o, (RD(o) & (uint32_t)(m)) | (uint32_t)(v))
#endif
static void pulse(const struct training_io *io, void (*delay)(void *, uint32_t)) {
    RM(0x50, ~0u, 0x01000000u);
    delay(io->ctx, 1);
    RM(0x50, ~0x01000000u, 0);
}
int training_mode8_after_dispatch(const struct training_io *io, void (*delay)(void *, uint32_t),
                                  unsigned rank, unsigned polls) {
    if (!io || !io->read || !io->write || !delay || !polls || (rank != 0 && rank != 1 && rank != 3))
        return -1;
    RM(4, ~0u, 0x04000000);
    RM(0x14, ~0x3fu, 0);
    RM(0x160, ~2u, 0);
    WR(0x98, 0x00ff55aa);
    WR(0x9c, 0xff00aa55);
    WR(0xa0, 0x00ff55aa);
    WR(0xa4, 0xff00aa55);
    WR(0xa8, 0x5aa5);
    RM(0xa24, ~0u, 0x40);
    RM(0xa24, ~0xc000u, rank == 3 ? 0xc000u : 0x4000u << rank);
    RM(0xa24, ~0u, 1);
    while (!(RD(0xa24) & 2)) {
        if (--polls == 0)
            return -3;
    }
    RM(0xa24, ~1u, 0);
    RM(0xa24, ~0xc000u, 0);
    RM(0xa24, ~0x40u, 0);
    if (RD(0xb8) >> 30)
        return -2; /* 4e24 post-trigger mode check */
    uint32_t b0 = RD(0xb0), b4 = RD(0xb4), p = training_period(b0, b4), raw[10];
    for (unsigned i = 0; i < 10; i++)
        raw[i] = RD(i == 9 ? 0x254 : 0x1f0 + 12 * i);
    if (training_validate(raw, p))
        return -4; /* fail closed; reset required */
    RM(4, ~0u, 0x20);
    RM(0x10, ~0u, 0x200);
    training_pack_raw(io, raw, p);
    pulse(io, delay);
    RM(0x10, ~0x200u, 0);
    RM(0x14, ~0x3fu, 0x2f);
    RM(4, ~0x04000000u, 0);
    for (unsigned i = 0; i < 10; i++) {
        WR(0x8b0 + 4 * i, 0);
        WR(0x910 + 4 * i, 0);
        WR(0x880 + 4 * i, 0);
        WR(0x8e0 + 4 * i, 0);
    }
    WR(0xdd0, 0);
    WR(0xdd4, 0);
    WR(0xdd8, 0);
    WR(0xddc, 0);
    pulse(io, delay);
    if ((RD(0xe8) & 0xffff) || (RD(0xec) & 3))
        return -5;
    return 0; /* original outer cleanup not included */
}

int training_mode8_inner(const struct training_io *io, void (*delay)(void *, uint32_t),
                         unsigned rank, unsigned polls) {
    if (!io || !io->read || !io->write || !delay || !polls || (rank != 0 && rank != 1 && rank != 3))
        return -1;
    if (io->read(io->ctx, 0xb8) >> 30)
        return -2;
    return training_mode8_after_dispatch(io, delay, rank, polls);
}
#undef RD
#undef WR
#undef RM

/* training_high_dispatch */
#define CT 0u
#define PH 1u
#define RD(s, o) io->read(io->ctx, (s), (o))
#define WR(s, o, v) io->write(io->ctx, (s), (o), (v))
#ifdef DDR_RMW_COMPACT
#define RM(s, o, k, v) cold_rmw(io, (s), (o), (k), (v))
#else
#define RM(s, o, k, v) WR(s, o, (RD(s, o) & (uint32_t)(k)) | (uint32_t)(v))
#endif
#define C(o) (0x10000u + (o))
static uint32_t high_rdphy(void *x, uint32_t o) {
    const struct cold_io *io = x;
    return RD(PH, o);
}
static void high_wrphy(void *x, uint32_t o, uint32_t v) {
    const struct cold_io *io = x;
    WR(PH, o, v);
}
static int train_phase(const struct cold_io *io, unsigned freq, unsigned rank, unsigned phase,
                       unsigned polls) {
    high_io p = {high_rdphy, high_wrphy, (void *)io};
    return high_train_1e48(&p, freq, rank, phase, polls);
}
static int train(const struct cold_io *io, unsigned freq, unsigned rank, unsigned polls) {
    return train_phase(io, freq, rank, 255, polls);
}
static unsigned high_prepare(const struct cold_io *io, unsigned freq) {
    unsigned changed = !(RD(CT, C(0x280)) & 0x80000000u);
    if (changed)
        RM(CT, C(0x280), ~0u, 0x80000000u);
    RM(CT, C(0x208), ~0u, 1);
    WR(CT, C(0x208), RD(CT, C(0x208)) ^ 16u);
    RM(PH, 4, ~0x400000u, 0);
    RM(PH, 0x50, ~0x10000000u, 0);
    RM(PH, 0xb0, ~0u, 0x800000u);
    RM(PH, 8, 0xf80fffffu, freq <= 1199 ? 0x800000u : freq <= 1599 ? 0x400000u : 0x100000u);
    return changed;
}
static void high_finish(const struct cold_io *io, unsigned changed) {
    RM(PH, 0xb0, ~0x800000u, 0);
    RM(PH, 0x160, ~1u, 0);
    RM(PH, 4, ~0u, 0x400000u);
    RM(PH, 0x50, ~0u, 0x1000000u);
    io->delay(io->ctx, 1);
    RM(PH, 0x50, ~0x1000000u, 0);
    if (changed)
        RM(CT, C(0x280), 0x7fffffffu, 0);
    RM(CT, C(0x208), ~1u, 0);
    WR(CT, C(0x208), RD(CT, C(0x208)) ^ 16u);
}
static int scan(const struct cold_io *io, unsigned freq, unsigned rank, unsigned mode,
                unsigned bank, unsigned polls, unsigned scan_requested, uint32_t stored,
                unsigned phase) {
    if (!scan_requested || (rank != 0 && rank != 3) || phase == 1)
        return train_phase(io, freq, rank, phase, polls);
    uint32_t base = mode ? ((RD(PH, 0xbc + 4 * (mode - 1)) >> 14) & 63u) : (RD(PH, 0) & 63u),
             off = 0xa2c + 16 * mode, mask = 0;
    int d;
    if (stored) {
        uint32_t candidate = ((4250000u / freq + stored) * freq) / 1000000u;
        if (candidate == 255 || !candidate)
            return -1;
        d = (int)(candidate > 18 ? 18 : candidate);
        if ((base + (uint32_t)d) & 1)
            d--;
    } else {
        for (unsigned d = (base & 1) ? 1 : 2; d <= 18; d += 2) {
            RM(PH, off, 0xfffff83fu, d << 6);
            int r = train(io, freq, 0, polls);
            if (r == -2)
                return -2;
            if (!r)
                mask |= 1u << d;
        }
        d = training_select(base, mask);
        if (d < 0)
            return -1;
    }
    RM(PH, off, 0xfffff83fu, (uint32_t)d << 6);
    RM(PH, 0x688, 0xfffffe1fu, 0x100);
    WR(CT, C(0xc80), 0);
    RM(CT, 0x580 + (bank << 20), 0xffc0ffffu, (base - 3u + (uint32_t)d) << 16);
    WR(CT, C(0xc80), 1);
    while (!(RD(CT, C(0xc84)) & 1u)) {
        if (!--polls)
            return -2;
    }
    return train_phase(io, freq, rank, phase, polls);
}
static int mode8(const struct cold_io *io, unsigned rank, unsigned polls, unsigned phase) {
    unsigned mode = RD(PH, 0xb8) >> 30,
             flag = mode ? ((RD(PH, 0xbc + 4 * (mode - 1)) >> 11) & 1u) : ((RD(PH, 4) >> 29) & 1u);
    if (!flag) {
        if (rank == 1)
            return 0;
        if (rank == 3)
            rank = 0;
    }
    if (phase != 1) {
        RM(PH, 4, ~0u, 0x20000);
        RM(PH, 0x160, 0xfffffc00u, 0x7e);
        RM(PH, 0x14, 0xfffff03fu, 0xa80);
        const uint32_t patterns[] = {0xaa55aa55, 0xaa55aa55, 0xaa55aa55, 0xaa55aa55, 0xaa55aa55,
                                     0xaaaa5555, 0xaaaa5555, 0x5555aaaa, 0xaa55aa55, 0x55aa55aa,
                                     0x55aa55aa, 0xaa55aa55, 0x5555,     0xaaaa,     0x5aa5};
        for (unsigned i = 0; i < 15; i++)
            WR(PH, 0x93c + 4 * i, patterns[i]);
        WR(PH, 0x98, 0x00ff55aa);
        WR(PH, 0x9c, 0xff00aa55);
        WR(PH, 0xa0, 0x00ff55aa);
        WR(PH, 0xa4, 0xff00aa55);
        WR(PH, 0xa8, 0x5aa5);
        RM(PH, 0xa24, ~0u, 0x40);
        RM(PH, 0xa24, ~0xc000u, rank == 3 ? 0xc000u : 0x4000u << rank);
        RM(PH, 0xa24, ~0u, 1);
        if (phase == 0)
            return 0;
    }
    while (!(RD(PH, 0xa24) & 2u)) {
        if (!--polls)
            return -2;
    }
    RM(PH, 0xa24, ~1u, 0);
    RM(PH, 0xa24, ~0xc000u, 0);
    RM(PH, 0xa24, ~0x40u, 0);
    if (RD(PH, 0xe8) & 0xffff)
        return -1;
    return (RD(PH, 0xec) & 3) ? -1 : 0;
}
int training_high_dispatch_ex(const struct cold_io *io, unsigned freq, unsigned rank, unsigned mode,
                              unsigned bank, unsigned op, unsigned polls, unsigned scan_requested,
                              uint32_t stored) {
    if (!io || !io->read || !io->write || !io->delay || !polls || freq <= 1065 ||
        (rank != 0 && rank != 1 && rank != 3) || mode > 3 || bank > 3 ||
        (op != 8 && op != 16 && op != 24))
        return -3;
    unsigned changed = high_prepare(io, freq);
    int r = 0;
    if (op & 16)
        r = scan(io, freq, rank, mode, bank, polls, scan_requested, stored, 255);
    if (!r && (op & 8))
        r = mode8(io, rank, polls, 255);
    if (r)
        return r;
    high_finish(io, changed);
    return 0;
}

int training_high_dispatch(const struct cold_io *io, unsigned freq, unsigned rank, unsigned mode,
                           unsigned bank, unsigned op, unsigned polls) {
    return training_high_dispatch_ex(io, freq, rank, mode, bank, op, polls, 1, 0);
}

/* Explicit per-channel persistent guard, replacing vendor stack scratch.
 * Valid only for the four high-frequency DFS calls. Do not call out of order.
 * Negative result leaves partially configured hardware; cold restart required. */
int training_high_async(const struct cold_io *io, unsigned freq, unsigned rank, unsigned mode,
                        unsigned bank, unsigned op, unsigned arg8, unsigned polls,
                        unsigned scan_requested, uint32_t stored,
                        struct training_async_state *state) {
    if (!io || !io->read || !io->write || !io->delay || !state || !polls || freq <= 1065 ||
        (rank != 0 && rank != 1 && rank != 3) || mode > 3 || bank > 3)
        return -3;
    unsigned phase = arg8 & 255u;
    if (op == 16 && arg8 == 0x100 && state->stage == 0) {
        state->changed = high_prepare(io, freq);
        state->stage = 1;
    } else if (op == 16 && arg8 == 1 && state->stage == 1)
        state->stage = 2;
    else if (op == 8 && arg8 == 0 && state->stage == 2)
        state->stage = 3;
    else if (op == 8 && arg8 == 0x201 && state->stage == 3)
        state->stage = 4;
    else
        return -3;
    int r = op == 16 ? scan(io, freq, rank, mode, bank, polls, scan_requested, stored, phase)
                     : mode8(io, rank, polls, phase);
    if (r) {
        state->stage = 5;
        return r;
    }
    if (arg8 & 0x200) {
        high_finish(io, state->changed);
        state->stage = 0;
    }
    return 0;
}
#undef CT
#undef PH
#undef RD
#undef WR
#undef RM
#undef C

/* training_math */
int training_select(uint32_t base, uint32_t pass_mask) {
    unsigned lo = 255, hi = 0;
    for (unsigned d = (base & 1) ? 1 : 2; d <= 18; d += 2)
        if (pass_mask & (1u << d)) {
            if (lo == 255)
                lo = d;
            hi = d;
        }
    if (lo == 255 || hi == 0)
        return -1;
    unsigned d = lo + 2;
    if (d > hi)
        d = hi;
    if (d > 18)
        d = 18;
    if ((base + d) & 1)
        d--;
    return (int)d;
}
uint32_t training_period(uint32_t b0, uint32_t b4) {
    uint32_t p = b4 & 0x7ff;
    return b0 & 1 ? p : p >> 1;
}
int training_validate(const uint32_t raw[10], uint32_t p) {
    if (!p || p > 2047)
        return -1;
    for (unsigned i = 0; i < 10; i++) {
        uint32_t a = (raw[i] & 1023) + (p >> 1), b = ((raw[i] >> 16) & 1023) + (p >> 1);
        if (a / p > 7 || b / p > 7)
            return -2;
    }
    return 0;
}
void training_pack_raw(const struct training_io *io, const uint32_t raw[10], uint32_t p) {
    for (unsigned i = 0; i < 10; i++) {
        uint32_t x = raw[i], a = (x & 1023) + (p >> 1), b = ((x >> 16) & 1023) + (p >> 1),
                 q = p ? a / p : 0, r = p ? b / p : 0, shift = 3 * i, mask = ~(7u << shift);
        uint32_t fine = (a - q * p) | ((b - r * p) << 16);
        io->write(io->ctx, 0x8b0 + 4 * i, x);
        io->write(io->ctx, 0x910 + 4 * i, x);
        io->write(io->ctx, 0x880 + 4 * i, fine);
        io->write(io->ctx, 0x8e0 + 4 * i, fine);
        const uint32_t off[4] = {0xdd0, 0xdd8, 0xdd4, 0xddc};
        for (unsigned k = 0; k < 4; k++)
            io->write(io->ctx, off[k],
                      (io->read(io->ctx, off[k]) & mask) | ((k < 2 ? q : r) << shift));
    }
}


/* high_train */
#define RD(o) io->read(io->ctx, (o))
#define WR(o, v) io->write(io->ctx, (o), (v))
int high_train_1e48(const high_io *io, uint32_t freq, uint32_t rank, uint32_t phase,
                    uint32_t max_poll) {
    if (freq <= 799)
        return 0;
    uint32_t mode = RD(0xb8) >> 30;
    uint32_t flag = mode ? ((RD(0xbc + 4 * (mode - 1)) >> 10) & 1) : ((RD(4) >> 28) & 1);
    if (!flag) {
        if (rank == 1)
            return 0;
        if (rank == 3)
            rank = 0;
    }
    if (phase != 1) {
        WR(0xac, 0x55aa);
        WR(0xa7c, 0xaa550000);
        uint32_t v = RD(0xa24);
        WR(0xa24, v | 0x20);
        v = RD(0xa24) & 0xffffcfffU;
        WR(0xa24, v | ((flag && rank == 3) ? 0x3000U : 0x1000U << (rank & 31)));
        v = RD(0xa24);
        WR(0xa24, v | 1);
        if (!phase)
            return 0;
    }
    uint32_t v;
    do {
        if (!max_poll--)
            return -2;
        v = RD(0xa24);
    } while (!(v & 2));
    v = RD(0xa24);
    WR(0xa24, v & ~1U);
    v = RD(0xa24);
    WR(0xa24, v & ~0x3000U);
    v = RD(0xa24);
    WR(0xa24, v & ~0x20U);
    if (RD(0xe8) & 0xffff)
        return -1;
    return (RD(0xec) & 3) ? -1 : 0;
}
#undef RD
#undef WR

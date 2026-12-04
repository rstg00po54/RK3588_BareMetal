#include "internal.h"

/* adjust_apply */
static uint32_t rd(const adjust_io *io, uint32_t a) {
    return io->read(io->ctx, a);
}
static void wr(const adjust_io *io, uint32_t a, uint32_t v) {
    io->write(io->ctx, a, v);
}
static uint32_t adj(uint32_t v, uint32_t d) {
    return (d & 0x200u) ? v - (d & 0x1ffu) : v + (d & 0x1ffu);
}
static void copy8(const adjust_io *io, uint32_t src, uint32_t dst, unsigned rank) {
    for (unsigned i = 0; i < 8; i++)
        wr(io, dst + 4 * i, rd(io, src + i * (rank ? 4 : 12)));
    wr(io, dst - 4, rd(io, src - 4)); /* original also copies preceding word */
}
int adjust_apply(const adjust_io *io, unsigned n, unsigned phase, const uint32_t delta[2]) {
    if (!io || !io->read || !io->write || !delta || n > 2 || phase > 1)
        return -1;
    for (unsigned r = 0; r < n; r++) {
        uint32_t d = delta[r];
        if (!phase) {
            copy8(io, r ? 0x770 : 0x190, r ? 0x824 : 0x7cc, r);
            copy8(io, r ? 0x794 : 0x614, r ? 0x854 : 0x7f4, r);
            wr(io, r ? 0x814 : 0x7c0, rd(io, r ? 0x764 : 0x574));
            uint32_t v = rd(io, 0x580 + r * 0x1e8);
            uint32_t lo = adj(v & 0x1ff, d);
            uint32_t packed = (v & 0x1ff0000) | lo;
            uint32_t hi = adj((packed >> 16) & 0x1ff, d >> 16);
            wr(io, 0x7c4 + r * 0x54, (packed & 0x1ff) | (hi << 16));
        } else {
            wr(io, r ? 0xdd8 : 0xdd0, rd(io, r ? 0xdc8 : 0xdc0));
            wr(io, r ? 0xddc : 0xdd4, rd(io, r ? 0xdcc : 0xdc4));
            for (unsigned i = 0; i < 10; i++) {
                uint32_t v = rd(io, (r ? 0x410 : 0x1f0) + 12 * i - (i == 9 ? 8 : 0));
                uint32_t lo = adj(v & 0x3ff, d), hi = adj((v >> 16) & 0x3ff, d >> 16);
                wr(io, (r ? 0x8e0 : 0x880) + 4 * i, lo | (hi << 16));
            }
            for (unsigned i = 0; i < 10; i++) {
                uint32_t v = rd(io, (r ? 0x500 : 0x490) + 12 * i - (i == 9 ? 8 : 0));
                wr(io, ((r && i == 9) ? 0x8e8 : (r ? 0x910 : 0x8b0)) + 4 * i, v);
            }
        }
    }
    return 0;
}

/* adjust_full */
#define RD(o) io->phy.read(ctx, (o))
#define WR(o, v) io->phy.write(ctx, (o), (v))
#ifdef DDR_RMW_COMPACT
static __attribute__((noinline, noclone)) void adjust_rmw(const adjust_full_io *io, uint32_t off,
                                                          uint32_t mask, uint32_t bits) {
    uint32_t old = io->phy.read(io->phy.ctx, off);
    io->phy.write(io->phy.ctx, off, (old & mask) | bits);
}
#define RM(o, k, v) adjust_rmw(io, (o), (k), (v))
#else
#define RM(o, k, v) WR(o, (RD(o) & (uint32_t)(k)) | (uint32_t)(v))
#endif
#define DELAY() io->delay(ctx, 1)
#define PULSE() io->pulse(ctx)
int adjust_3af4(const adjust_full_io *io, unsigned type, unsigned freq, unsigned n, uint32_t t44,
                uint32_t t1ec, uint16_t *out0, uint16_t *out1, unsigned polls,
                uint32_t *reject_mask) {
    if (reject_mask)
        *reject_mask = 0;
    if (!io || !io->phy.read || !io->phy.write || !io->enter || !io->leave || !io->delay ||
        !io->pulse || n > 2 || !polls)
        return -2;
#ifdef DDR_COLD_ONLY
    if (type != 8)
        return -2;
#endif
    if (freq <= 1599 && !out0 && !out1)
        return 0;
    void *ctx = io->phy.ctx;
    unsigned saved = io->enter(ctx);
    unsigned bit = RD(4) & 0x400000u;
    if (bit)
        RM(4, ~0x400000u, 0);
    RM(0xb0, ~0u, 0x800000);
    if (type == 9) {
        RM(0xa24, 0xffffff87u, 0);
        RM(0x684, ~0u, 0x10);
    } else {
        RM(0xaec, ~0u, 0x8d000);
        RM(0x6a4, 0xffe0ffffu, t44 << 16);
        RM(0x6a4, 0x7fffffffu, 0);
        RM(0x688, 0xff03ffffu, t1ec << 18);
        RM(0x684, ~0x80u, 0);
    }
    for (unsigned p = 0; p < 2; p++) {
        uint16_t *out = p ? out1 : out0;
        if ((out0 || out1) && !out)
            continue;
        uint32_t d[2] = {0, 0};
        unsigned ok = 1;
        for (unsigned r = 0; r < n; r++) {
            RM(0x688, 0xfcffffffu, 0x1000000u << r);
            if (type == 9)
                RM(0xa24, ~0u, 1);
            uint32_t start = p ? 4 : 2;
            RM(0x684, ~0u, start);
            unsigned remaining = polls;
            do {
                if (!remaining--)
                    return -3;
            } while (!(RD(0x684) & 1));
            RM(0x684, ~start, 0);
            d[r] = RD(p ? 0x690 : 0x68c);
            uint32_t a = RD(0x69c), b = RD(0x6a0);
            if (type == 9)
                RM(0xa24, ~1u, 0);
            if (!adjust_sample_valid(d[r], a, b, r, p)) {
                ok = 0;
                if (reject_mask)
                    *reject_mask |= 1u << (2 * p + r);
                break;
            }
            PULSE();
            if (out) {
                out[2 + 2 * r] = (a & 1023) + (b & 1023);
                out[3 + 2 * r] = ((a >> 16) & 1023) + ((b >> 16) & 1023);
            }
        }
        if (ok && !out0 && !out1) {
            adjust_apply(&io->phy, n, p, d);
            RM(4, ~0u, p ? 0x20 : 8);
            RM(0x10, ~0u, p ? 0x200 : 0x100);
            DELAY();
            RM(0x10, ~(p ? 0x200u : 0x100u), 0);
        }
    }
    RM(4, ~0u, 5);
    DELAY();
    RM(4, ~5u, 0);
    RM(0xb0, ~0x800000u, 0);
    if (bit)
        RM(4, ~0u, 0x400000u);
    PULSE();
    RM(0x10, ~0u, 0x40);
    WR(0x694, 0);
    WR(0x698, 0);
    RM(0x10, ~0x40u, 0);
    PULSE();
    io->leave(ctx, saved);
    return 0;
}
#undef RD
#undef WR
#undef RM
#undef DELAY
#undef PULSE

/* adjust_sample */
int adjust_sample_valid(uint32_t s, uint32_t a, uint32_t b, uint32_t rank, uint32_t phase) {
    rank &= 31;
    uint32_t lo = (((s >> 26) | (s >> 10)) & 3) >> rank;
    uint32_t hi = (((s >> 28) | (s >> 12)) & 3) >> rank;
    if ((lo & 1) || (phase && (s & (1U << 14))) || (a & 1023) == 1023 || (b & 1023) == 1023)
        return 0;
    if ((hi & 1) || (phase && (s & (1U << 30))) || ((a >> 16) & 1023) == 1023 ||
        ((b >> 16) & 1023) == 1023)
        return 0;
    return 1;
}

#include "internal.h"

/* pll */
/* All arithmetic below deliberately uses vendor unsigned 32-bit arithmetic. */
static uint32_t div0(uint32_t a, uint32_t b) {
    return b ? a / b : 0;
}
int pll_program(const pll_io *io, uint64_t phy, uint64_t cru, uint32_t hz, uint32_t rate,
                uint32_t bank, uint32_t header, uint32_t guard) {
    if (!io || !io->read || !io->write || !io->delay || bank > 1)
        return -2;
    uint32_t ref = hz / 1000000u, twice = ref * 2u, m = 0, p = 0, s = 0;
    uint64_t b = phy + bank * 32u;
#define W(a, v) io->write(io->ctx, (a), (v))
#define R(a) io->read(io->ctx, (a))
    if (rate == ref) {
        W(b, 0x80008000);
        return 0;
    }
    if (rate - 52u > 6548u)
        return -3;
    int found = 0;
    for (s = 0; s < 7 && !found; s++) {
        uint32_t vco = rate << s;
        if (vco - 3300u > 3300u)
            continue;
        for (p = 1; p < 5; p++) {
            m = div0(p * 6600u, twice);
            while (m > 63u) {
                if (vco >= div0(twice * m, p)) {
                    found = 1;
                    break;
                }
                m--;
            }
            if (found)
                break;
        }
        if (found)
            break;
    }
    if (!found)
        return -3;
    uint32_t mod = (header >> 1) & 255u, step = 0, span = 0, direction = 0;
    uint32_t save = R(cru + 0x594);
    W(cru + 0x594, 0xc00040);
    if (mod) {
        uint32_t target = ((header >> 9) & 255u) * 1000u, mode = (header >> 17) & 3u;
        uint32_t depth = mod * 10u, clock = ref * 1000000u;
        uint32_t q = div0(div0(div0(clock, target), p), 25u);
        span = div0(div0(depth * 26u * m, q), 10000u);
        direction = mode ? mode != 1 : 3;
        if (q > 255)
            step = 255;
        else {
            uint32_t c = div0(clock, p), hi = div0(div0(c, q + 1), 25u), lo = div0(div0(c, q), 25u);
            step = (target - hi < lo - target) ? q + 1 : q;
        }
        if (q > 255 && !span)
            span = 1;
        else {
            if (!span)
                span = 1;
            else if (span > 62)
                span = 63;
            else {
                uint32_t a = div0(div0(span * 10000u * step, m), 26),
                         z = div0(div0((span + 1) * 10000u * step, m), 26);
                if (depth - a > z - depth)
                    span++;
            }
            if (span * step > 512)
                span = div0(512, step);
        }
    }
    W(b, 0x80008000);
    W(b + 4, 0x20002000);
    W(b, 0x03ff0000 | m);
    W(b + 4, 0x01ff0000 | p | (s << 6));
    W(b + 8, 0xffff0000);
    if (mod) {
        W(b + 12, 0xffff0000 | step | (span << 8) | (direction << 14));
        W(b + 16, 0x10001);
    }
    W(b + 4, 0x20000000);
    int locked = 0;
    for (unsigned i = 0; i < 1000; i++) {
        io->delay(io->ctx, 1);
        if (R(b + 24) & 0x8000) {
            locked = 1;
            break;
        }
    }
    if (locked || !guard)
        W(b, 0x80000000);
    (void)R(cru + 0x594);
    W(cru + 0x594, 0xc00000 | (save & 0xc0));
    return (!locked && guard) ? -4 : 0;
#undef W
#undef R
}
#undef W
#undef R

/* switch */
static int wait_bit(const pll_io *io, uint64_t a, uint32_t bit, uint32_t expected, uint32_t limit) {
    for (uint32_t i = 0; i < limit; i++)
        if ((io->read(io->ctx, a) & bit) == expected)
            return 0;
    return -1;
}
static int commit(const pll_io *io, uint64_t c, uint32_t limit) {
    io->write(io->ctx, c + 0xc80, 1);
    return wait_bit(io, c + 0xc84, 1, 1, limit);
}
int dfi_pll_switch(const pll_io *io, uint64_t ctl, uint64_t phy, uint64_t cru, uint64_t grf,
                   uint32_t ch, uint32_t typ, uint32_t bank, uint32_t hz, uint32_t rate,
                   uint32_t header, uint32_t limit, uint32_t guard) {
    if (!io || !io->read || !io->write || !io->delay || ch > 3 || bank > 1 || !limit)
        return -2;
    uint64_t c = ctl + 0x10000, g = grf + 0x130 + 4 * (ch & 1);
#define W(a, v) io->write(io->ctx, (a), (v))
#define R(a) io->read(io->ctx, (a))
    W(c + 0xc80, 0);
    W(c + 0x510, R(c + 0x510) & ~1u);
    W(c + 0x510, R(c + 0x510) | 32u);
    if (commit(io, c, limit) || wait_bit(io, c + 0x514, 1, 0, limit))
        return -5;
    W(g, 0x80000);
    io->delay(io->ctx, 1);
    if (typ == 9)
        W(phy + 0xa00, 0x20002);
    W(g, 0x30000);
    int rc = pll_program(io, phy, cru, hz, rate, bank, header, guard);
    if (rc)
        return rc;
    W(phy + 0x300, 0x10000 | bank);
    W(phy + 0xa00, 0x20000);
    W(g, 0x80008);
    W(c + 0xc80, 0);
    W(c + 0x510, R(c + 0x510) & ~32u);
    if (commit(io, c, limit) || wait_bit(io, c + 0x514, 1, 1, limit))
        return -6;
    W(c + 0xc80, 0);
    W(c + 0x510, R(c + 0x510) | 1u);
    if (commit(io, c, limit))
        return -7;
    return 0;
#undef W
#undef R
}
#undef W
#undef R

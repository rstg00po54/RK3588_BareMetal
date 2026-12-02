#include "switch.h"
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

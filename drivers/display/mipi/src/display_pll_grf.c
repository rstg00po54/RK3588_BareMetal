// SPDX-License-Identifier: GPL-2.0-only
/* RK3588 PLL and display GRF fields based on Rockchip U-Boot next-dev. */
#include "display_pll_grf.h"
#define MODE 0xfd7c0280u
static int read_pll(const struct display_cru_io *io, uintptr_t base, unsigned shift, uint32_t *hz) {
    uint32_t mode, a, b, c, lock, end;
    *hz = 0;
    if (io->read(io->ctx, MODE, &mode))
        return -2;
    if (((mode >> shift) & 3u) != 1)
        return 0;
    if (io->read(io->ctx, base, &a) || io->read(io->ctx, base + 4, &b) ||
        io->read(io->ctx, base + 8, &c) || io->read(io->ctx, base + 24, &lock) ||
        io->read(io->ctx, MODE, &end))
        return -2;
    if (((end ^ mode) & (3u << shift)) || (b & (1u << 13)) || !(lock & (1u << 15)))
        return 0;
    unsigned m = a & 1023, p = b & 63, s = (b >> 6) & 7;
    int32_t k = (int32_t)(c & 65535u);
    if (k >= 32768)
        k -= 65536;
    if (!m || !p)
        return 0;
    int64_t mult = (int64_t)m * 65536 + k;
    if (mult <= 0)
        return 0;
    uint64_t n = 24000000ull * (uint64_t)mult, d = (uint64_t)p * 65536 * (1u << s);
    if (n % d || n / d > UINT32_MAX)
        return 0;
    *hz = (uint32_t)(n / d);
    return 0;
}
int display_pll_read(const struct display_cru_io *io, struct display_pll_rates *out) {
    if (!io || !io->authorized || !io->read || !out)
        return -1;
    struct display_pll_rates r = {0};
    if (read_pll(io, 0xfd7c01c0u, 2, &r.gpll) || read_pll(io, 0xfd7c01a0u, 8, &r.cpll) ||
        read_pll(io, 0xfd7c0160u, 4, &r.v0pll) || read_pll(io, 0xfd7c0180u, 6, &r.aupll))
        return -2;
    *out = r;
    return 0;
}
static int grf(const struct display_cru_io *io, uintptr_t addr, uint32_t mask, uint32_t value) {
    uint32_t v;
    if (!io || !io->authorized || !io->read || !io->write)
        return -1;
    if (io->write(io->ctx, addr, (mask << 16) | (value & mask)) || io->read(io->ctx, addr, &v))
        return -2;
    return (v & mask) == value ? 0 : -3;
}
int display_grf_dphy(const struct display_cru_io *io, unsigned port) {
    if (port > 1)
        return -1;
    return grf(io, port ? 0xfd5ec000u : 0xfd5e8000u, 1, 0);
}
int display_grf_rgb888(const struct display_cru_io *io, unsigned port) {
    if (port > 1)
        return -1;
    return grf(io, 0xfd5a4000u + 4 * port, 0xff, 0x50);
}

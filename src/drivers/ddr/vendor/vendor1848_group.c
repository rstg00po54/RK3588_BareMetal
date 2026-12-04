#include "vendor1848_group.h"
#if __has_include("internal.h")
#include "internal.h"
#else
#include "training_high_dispatch.h"
#endif
static uint32_t rd(const struct cold_io *io, uint32_t o) {
    return io->read(io->ctx, COLD_PHY, o);
}
static void wr(const struct cold_io *io, uint32_t o, uint32_t v) {
    io->write(io->ctx, COLD_PHY, o, v);
}
static void rm(const struct cold_io *io, uint32_t o, uint32_t mask, uint32_t v) {
    wr(io, o, (rd(io, o) & mask) | v);
}
static void pulse(const struct cold_io *io) {
    rm(io, 0x50, ~0u, 0x1000000u);
    io->delay(io->ctx, 1);
    rm(io, 0x50, ~0x1000000u, 0);
}
int vendor1848_group_scan(const struct cold_io *io, unsigned polls,
                          struct vendor1848_group_result *out) {
    if (!out)
        return -1;
    *out = (struct vendor1848_group_result){0};
    if (!io || !io->read || !io->write || !io->delay || !polls)
        return -1;
    /* Physical CH0 readback is 0x2738; accept only the observed bit-13
  * variant in addition to 0x0738. Bit semantics not yet proven. */
    if ((rd(io, 0xb8) & ~0x2000u) != 1848u)
        return -1;
    out->stage = 1;
    for (unsigned o = 0xb00; o < 0xb48; o += 4)
        rm(io, o, 0xfffc45ffu, 0x200u);
    out->stage = 2;
    for (unsigned fine = 0; fine < 8; fine++)
        for (unsigned coarse = 0; coarse < 8; coarse++) {
            if (fine && coarse)
                continue;
            uint32_t v = 0x200u | (fine << 11) | (coarse << 15);
            rm(io, 0xb48, 0xfffc47ffu, v);
            rm(io, 0xb4c, 0xfffc47ffu, v);
            pulse(io);
            int rc = training_high_dispatch_ex(io, 1848, 0, 0, 0, 16, polls, 0, 0);
            if (rc)
                return rc;
            uint16_t sums[2] = {1, 0};
            for (unsigned j = 0; j < 16; j++) {
                unsigned off = 12 * (j & 7), g = j >> 3, shift = 16 * g;
                uint32_t a = rd(io, 0x190 + off), b = rd(io, 0x614 + off);
                sums[g] = (uint16_t)(sums[g] + ((a >> shift) & 1023u) - ((b >> shift) & 1023u));
            }
            for (unsigned g = 0; g < 2; g++)
                if (sums[g] > out->score[g]) {
                    out->score[g] = sums[g];
                    out->fine[g] = fine;
                    out->coarse[g] = coarse;
                }
            out->candidates++;
        }
    out->stage = 3;
    for (unsigned g = 0; g < 2; g++)
        rm(io, 0xb48 + 4 * g, 0xfffc47ffu,
           0x200u | ((uint32_t)out->fine[g] << 11) | ((uint32_t)out->coarse[g] << 15));
    pulse(io);
    out->stage = 4;
    return 0;
}

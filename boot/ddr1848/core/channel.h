#ifndef RK3588_CHANNEL_H
#define RK3588_CHANNEL_H
#include <stdint.h>
/* Abstract addresses only. Hook receives original helper offset and 6 ABI args.
 * Helpers must implement their effects or return error; no physical backend. */
struct channel_io {
    void *ctx;
    uint32_t (*read)(void *, uint64_t);
    void (*write)(void *, uint64_t, uint32_t);
    void (*delay)(void *, uint32_t);
    int (*helper)(void *, uint32_t, const uint64_t[6]);
};
struct channel_config {
    uint64_t h, r;
    uint64_t b[4], phy[4], cru[4], grf[2], reset;
    uint32_t active[4], row0[4], row1[4], ranks[4], geom14[4], col[4], geom8[4], map[4];
    uint32_t freq, type, mode, bank, h_e8, h_ec, h100, row_byte1;
};
/* LPDDR4/4X mode0/1, bank0. -1 timeout, -2 bad input, -3 helper failure.
 * Only orchestration; caller must provide helper implementations. */
int channel_lp4(const struct channel_io *, struct channel_config *, unsigned polls);
#endif

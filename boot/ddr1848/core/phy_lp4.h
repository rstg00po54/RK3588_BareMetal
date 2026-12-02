#ifndef PHY_LP4_H
#define PHY_LP4_H
#include <stdint.h>
/* Offline interface: register offsets, no physical backend supplied. */
struct phy_io {
    void *ctx;
    uint32_t (*read_phy)(void *, uint32_t);
    void (*write_phy)(void *, uint32_t, uint32_t);
    uint32_t (*read_ctl)(void *, uint32_t);
};
int phy_lp4(const struct phy_io *io, const uint32_t p[37], const uint32_t t[171],
            const uint8_t row[21], unsigned ranks, unsigned row0, unsigned row1, unsigned mode,
            unsigned bank, unsigned flag);
#endif

#ifndef DCPHY_TX_H
#define DCPHY_TX_H
#include "dcphy.h"
enum dcphy_reset
{
    DCPHY_APB_RESET,
    DCPHY_MASTER_RESET
};
struct dcphy_io
{
    void *ctx;
    int (*read)(void *, uint16_t, uint32_t *);
    int (*write)(void *, uint16_t, uint32_t);
    int (*reset)(void *, enum dcphy_reset, int);
    void (*delay_us)(void *, unsigned);
};
/* Exclusive cold-start PHY access, clocks and DPHY GRF mode already verified.
 * Currently supports exact 800, 960, 1000 Mbps, 20MHz escape clock.
 * Return -1 invalid, -2 I/O, -3 PLL timeout, -4 cleanup failure. */
int dcphy_tx_start(const struct dcphy_io *, uint32_t ref_hz, uint64_t rate_hz, unsigned lanes);
#endif

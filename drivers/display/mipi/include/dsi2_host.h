/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef DSI2_HOST_H
#define DSI2_HOST_H
#include "dsi2_uboot_plan.h"
#include <stddef.h>
struct dsi2_io {
    void *ctx;
    int (*read)(void *, uint16_t, uint32_t *);
    int (*write)(void *, uint16_t, uint32_t);
    void (*delay_us)(void *, unsigned);
    int (*apb_reset)(void *, int);
    int (*phy_power)(void *, int);
};
struct dsi2_host {
    const struct dsi2_io *io;
    unsigned vc;
    int ready, noncontinuous;
};
/* Caller owns powered, mapped host and PHY, known-good clocks/reset and panel power. */
int dsi2_host_start(struct dsi2_host *, const struct dsi2_io *, const struct dsi2_uboot_config *,
                    int noncontinuous);
int dsi2_host_stop(struct dsi2_host *);
/* Returns 0 for success. On transport failure reinitialize the host. */
int dsi2_write(struct dsi2_host *, uint8_t type, int lp, const uint8_t *, size_t);
/* Return actual number of received bytes, or negative error. */
int dsi2_dcs_read(struct dsi2_host *, uint8_t cmd, uint8_t *, size_t, unsigned timeout_us);
/* U-Boot panel-init-sequence, validate entire stream before transmitting. No DSC. */
int dsi2_panel_sequence(struct dsi2_host *, const uint8_t *, size_t, int lp);
#endif

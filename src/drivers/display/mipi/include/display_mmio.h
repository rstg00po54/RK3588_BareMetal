#ifndef DISPLAY_MMIO_H
#define DISPLAY_MMIO_H
#include "dsi2_host.h"
#include "dcphy_tx.h"
#include "rk3588_display_platform.h"
struct display_mmio {
    void *ctx;
    int (*read32)(void *, uintptr_t, uint32_t *);
    int (*write32)(void *, uintptr_t, uint32_t);
    void (*delay_us)(void *, unsigned);
    unsigned port;
    uint32_t ref_hz, lane_hz;
    unsigned lanes;
    /* Set only after board owner verifies domain/clock/reset/mappings,
    DPHY GRF mode, and exclusive ownership. Clear after quiesce. */
    int authorized;
};
int display_mmio_bind(struct display_mmio *, struct dsi2_io *);
int display_mmio_vop_read(void *, uint16_t, uint32_t *);
int display_mmio_vop_write(void *, uint16_t, uint32_t);
#endif

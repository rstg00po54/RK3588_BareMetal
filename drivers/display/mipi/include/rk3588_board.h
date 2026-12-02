/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef RK3588_BOARD_H
#define RK3588_BOARD_H
#include "display_pipeline.h"
#include "display_mmio.h"
#include "display_pll_grf.h"
#include "vop_pmu.h"
#include "vop_mmu.h"
enum rk_board_stage
{
    RK_BOARD_NONE,
    RK_BOARD_CLAIM,
    RK_BOARD_PLL,
    RK_BOARD_ROOTS,
    RK_BOARD_PMU,
    RK_BOARD_LINK,
    RK_BOARD_PREFLIGHT,
    RK_BOARD_DPHY_GRF,
    RK_BOARD_VOP,
    RK_BOARD_MMU,
    RK_BOARD_PIPELINE,
    RK_BOARD_RUNNING
};
struct rk_board_ops
{
    void *ctx;
    int (*read32)(void *, uintptr_t, uint32_t *);
    int (*write32)(void *, uintptr_t, uint32_t);
    void (*delay_us)(void *, unsigned);
    /* Verify exclusive ownership, RAM mapping, panel wiring, stable root
    clocks/rates, QoS and no active DMA; no display MMIO before power-on. */
    int (*claim)(void *, const struct display_config *);
    /* After clocks and resets verified: configure VOP standby, other planes disabled, RGB888 output/polarity.
    Must independently confirm all scanout/writeback DMA stopped; MMU paging
    is checked and disabled by the adapter after this callback. */
    int (*prepare_vop)(void *, const struct display_config *);
    int (*panel_power)(void *, int);
    int (*backlight)(void *, int);
    int (*cache_clean)(void *, void *, size_t);
    /* Must tolerate partial initialization; verify DMA stopped, no unsafe
    MMIO when domain inaccessible. Do not gate clocks or revoke mappings. */
    int (*quiesce)(void *);
};
struct rk3588_board
{
    struct display_pipeline pipe;
    struct display_board board;
    struct display_mmio mmio;
    struct display_cru_io cru;
    struct vop_pmu_result pmu;
    struct vop_mmu_snapshot mmu;
    struct rk_display_snapshot snapshot;
    struct display_pll_rates rates;
    struct display_config config;
    const struct rk_board_ops *ops;
    enum rk_board_stage stage;
    int stage_error, claim_attempted;
};
/* Zero initialize before first use. Ops must outlive running board.
 * No native defaults for unknown panel or board. On cleanup failure
 * keep state and allocation; manual recovery may be required. */
int rk3588_board_start(struct rk3588_board *, const struct rk_board_ops *,
                       const struct display_config *);
int rk3588_board_stop(struct rk3588_board *);
#endif

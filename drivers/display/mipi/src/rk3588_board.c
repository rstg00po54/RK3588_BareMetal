// SPDX-License-Identifier: GPL-2.0-only
#include "rk3588_board.h"
static int fail(struct rk3588_board *b, int rc)
{
    b->stage_error = rc;
    return rc;
}
static int prepare(void *ctx, unsigned port, uint32_t pixel, uint32_t sys)
{
    struct rk3588_board *b = ctx;
    const struct rk_board_ops *o = b->ops;
    struct display_cru_plan plan;
    uint32_t v;
    int rc;
    if (port != b->config.port || pixel != b->config.mode.pixel_hz || sys != b->config.link.sys_hz)
        return fail(b, -1);
    b->stage = RK_BOARD_CLAIM;
    b->claim_attempted = 1;
    if ((rc = o->claim(o->ctx, &b->config)))
        return fail(b, rc);
    b->cru.authorized = 1;
    b->stage = RK_BOARD_PLL;
    if ((rc = display_pll_read(&b->cru, &b->rates)))
        return fail(b, rc);
    if ((rc = display_cru_make_plan(port, &b->rates, pixel, sys, &plan)))
        return fail(b, rc);
    b->stage = RK_BOARD_ROOTS;
    if ((rc = display_cru_enable_roots(&b->cru)))
        return fail(b, rc);
    b->stage = RK_BOARD_PMU;
    const struct vop_pmu_io pm = {o->ctx, o->read32, o->write32, o->delay_us, 1};
    if ((rc = vop_pmu_power_on(&pm, &b->pmu)))
        return fail(b, rc);
    b->stage = RK_BOARD_LINK;
    if ((rc = display_cru_enable_link(&b->cru, port, &b->rates, pixel, sys)))
        return fail(b, rc);
    b->stage = RK_BOARD_PREFLIGHT;
    const uint32_t hz[] = {b->rates.gpll, b->rates.cpll, b->rates.v0pll, b->rates.spll};
    if ((rc = rk_display_preflight(port, hz, o->read32, o->ctx, &b->snapshot)))
        return fail(b, rc);
    if (b->snapshot.blockers || b->snapshot.sys_hz != sys)
        return fail(b, -3);
    /* A/H/P VOP bus resets and VP2 DCLK, VOPGRF, PMU, channel resets.
    Refuse asserted reset rather than blindly deassert an unknown state. */
    if (o->read32(o->ctx, 0xfd7c0ad0u, &v))
        return fail(b, -2);
    if (v & 0x3f0u)
        return fail(b, -3);
    if (o->read32(o->ctx, 0xfd7c0ad4u, &v))
        return fail(b, -2);
    if (v & 0x30au)
        return fail(b, -3);
    b->stage = RK_BOARD_DPHY_GRF;
    if ((rc = display_grf_dphy(&b->cru, port)))
        return fail(b, rc);
    b->stage = RK_BOARD_VOP;
    if ((rc = o->prepare_vop(o->ctx, &b->config)))
        return fail(b, rc);
    b->stage = RK_BOARD_MMU;
    const struct vop_mmu_io mi = {b->cru, o->delay_us, 1};
    if ((rc = vop_mmu_disable_paging(&mi, &b->mmu)))
        return fail(b, rc);
    b->mmio.authorized = 1;
    b->stage = RK_BOARD_PIPELINE;
    return 0;
}
static int vr(void *ctx, uint16_t off, uint32_t *v)
{
    return display_mmio_vop_read(&((struct rk3588_board *)ctx)->mmio, off, v);
}
static int vw(void *ctx, uint16_t off, uint32_t v)
{
    return display_mmio_vop_write(&((struct rk3588_board *)ctx)->mmio, off, v);
}
static int rgb(void *ctx, unsigned port)
{
    struct rk3588_board *b = ctx;
    if (!b->mmio.authorized || port != b->config.port)
        return -1;
    return display_grf_rgb888(&b->cru, port);
}
static int panel(void *ctx, int on)
{
    struct rk3588_board *b = ctx;
    return b->ops->panel_power(b->ops->ctx, on);
}
static int light(void *ctx, int on)
{
    struct rk3588_board *b = ctx;
    return b->ops->backlight(b->ops->ctx, on);
}
static int clean(void *ctx, void *p, size_t n)
{
    struct rk3588_board *b = ctx;
    return b->ops->cache_clean(b->ops->ctx, p, n);
}
static int quiesce(void *ctx)
{
    struct rk3588_board *b = ctx;
    if (!b->claim_attempted)
        return 0;
    int rc = b->ops->quiesce(b->ops->ctx);
    if (rc || !b->mmio.authorized)
        return rc;
    rc = vop_mmu_snapshot(&b->cru, &b->mmu);
    if (rc)
        return rc;
    return (b->mmu.active_vps || b->mmu.unsafe_mmus ||
            ((b->mmu.status[0] | b->mmu.status[1]) & VOP_MMU_PAGING))
               ? -4
               : 0;
}
int rk3588_board_start(struct rk3588_board *b, const struct rk_board_ops *o,
                       const struct display_config *c)
{
    if (!b || b->pipe.phase || b->claim_attempted || !o || !c || !o->read32 || !o->write32 ||
        !o->delay_us || !o->claim || !o->prepare_vop || !o->panel_power || !o->backlight ||
        !o->cache_clean || !o->quiesce)
        return -1;
    *b = (struct rk3588_board){.ops = o, .config = *c};
    b->cru = (struct display_cru_io){o->ctx, o->read32, o->write32, 0};
    b->mmio = (struct display_mmio){.ctx = o->ctx,
                                    .read32 = o->read32,
                                    .write32 = o->write32,
                                    .delay_us = o->delay_us,
                                    .port = c->port,
                                    .ref_hz = 24000000u,
                                    .lane_hz = c->link.lane_hz,
                                    .lanes = c->link.lanes,
                                    .authorized = 0};
    b->board = (struct display_board){.ctx = b,
                                      .prepare = prepare,
                                      .vop_read = vr,
                                      .vop_write = vw,
                                      .grf_rgb888 = rgb,
                                      .panel_power = panel,
                                      .backlight = light,
                                      .cache_clean = clean,
                                      .quiesce = quiesce};
    if (display_mmio_bind(&b->mmio, &b->board.host_io))
        return -1;
    int rc = display_pipeline_start(&b->pipe, &b->board, &b->config);
    if (!rc)
    {
        b->stage = RK_BOARD_RUNNING;
        return 0;
    }
    if (!b->stage_error)
        b->stage_error = rc;
    if (!b->pipe.phase)
    {
        b->mmio.authorized = b->cru.authorized = b->claim_attempted = 0;
    }
    return rc;
}
int rk3588_board_stop(struct rk3588_board *b)
{
    if (!b)
        return -1;
    if (!b->pipe.phase)
        return b->claim_attempted ? -4 : 0;
    int rc = display_pipeline_stop(&b->pipe);
    if (!rc)
    {
        b->mmio.authorized = b->cru.authorized = b->claim_attempted = 0;
        b->stage = RK_BOARD_NONE;
    }
    return rc;
}

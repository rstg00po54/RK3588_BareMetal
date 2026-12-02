#include "rk3588_emmc.h"

/* 依据 USBPlug v1.11 文件偏移 f55c、82ac、3370 恢复。
 * 不发送 MMC 命令，不读写 eMMC 用户数据。 */
#define CRU_EMMC_CLK 0xfd7c0434u
#define PHY 0xfe2e052cu

static int valid(const struct rk3588_emmc_io *io) {
    return io && io->read32 && io->write32 && io->delay_us;
}

int rk3588_emmc_clock_plan(uint32_t hz, struct rk3588_emmc_clock *out) {
    if (!out)
        return -1;
    *out = (struct rk3588_emmc_clock){0};
    if (!hz)
        return 1;
    if (hz >= 200000000u) {
        out->divider = 3;
    } else if (hz >= 150000000u) {
        out->source = 1;
        out->divider = 5;
    } else if (hz >= 100000000u) {
        out->divider = 6;
    } else if (hz >= 50000000u) {
        out->divider = 12;
    } else {
        out->source = 2;
        out->divider = hz < 24000000u ? 64u : 1u;
    }
    /* 835c..8374：保持原厂 ADD、ORR 的计算顺序，不改写成猜测的位域。 */
    out->cru_value = (0x00ffff00u + (out->divider << 8)) |
                     (out->source << 14) | 0xff000000u;
    return 0;
}

int rk3588_emmc_iomux(const struct rk3588_emmc_io *io) {
    if (!valid(io))
        return -1;
    io->write32(io->ctx, 0xfd5f8040u, 0xffff1111u);
    io->write32(io->ctx, 0xfd5f8058u, 0xffff1111u);
    io->write32(io->ctx, 0xfd5f805cu, 0xffff1111u);
    uint32_t x = io->read32(io->ctx, 0xfe0300a8u);
    io->write32(io->ctx, 0xfe0300a8u, x & 0xffffu);
    return 0;
}

int rk3588_emmc_clock_set(const struct rk3588_emmc_io *io, uint32_t hz) {
    if (!valid(io))
        return -1;
    struct rk3588_emmc_clock plan;
    int rc = rk3588_emmc_clock_plan(hz, &plan);
    if (rc)
        return rc;
    io->write32(io->ctx, CRU_EMMC_CLK, plan.cru_value);
    return 0;
}

int rk3588_emmc_phy_set(const struct rk3588_emmc_io *io, uint32_t hz,
                       uint32_t timing, unsigned polls) {
    if (!valid(io) || !polls)
        return -1;
#define R(o) io->read32(io->ctx, PHY + (o))
#define W(o, v) io->write32(io->ctx, PHY + (o), (v))
    W(0, R(0) | 1u);
    W(0x14, 0x001f0000u);
    if (hz < 100000000u) {
        W(0x2dc, 0);
        W(0x2d4, 0);
        W(0x2d8, 0x80000000u);
        W(0x2e4, 0);
        W(0, R(0) & ~0x100u);
        return 0;
    }

    W(0x2d8, 0);
    W(0x2d4, 2);
    io->delay_us(io->ctx, 2);
    W(0x2d4, 0);
    W(0x2d4, 0x00050201u);
    /* 原厂 3404..341c 等待 (DLL_STATUS & 0x300) == 0x100。 */
    unsigned i;
    for (i = 0; i < polls; ++i) {
        if ((R(0x314) & 0x300u) == 0x100u)
            break;
        io->delay_us(io->ctx, 1);
    }
    if (i == polls)
        return -2;
    if (timing == 10) {
        W(0x2dc, 0x29000006u);
        W(0x2d8, 0x88000000u);
        W(0x2e0, 0x09000004u);
        W(0x2e4, 0x59000006u);
    } else {
        W(0x2d8, 0x88000000u);
        W(0x2dc, 0x2900000cu);
    }
    return 0;
#undef R
#undef W
}

/* RK3588 HS200 独立序列：固定板卡时钟已设，SDCLK 停止。
 * 使用 RK3588 对应的 RX/ TX/ STRBIN 初始参数；不改变旧 PHY 路径。 */
int rk3588_emmc_hs200_phy(const struct rk3588_emmc_io *io, unsigned polls) {
    if (!valid(io) || !polls) return -1;
    const uint32_t b = RK3588_EMMC_BASE;
    uint32_t ctrl = io->read32(io->ctx, b + 0x52c);
    io->write32(io->ctx, b + 0x52c, (ctrl | 1u) & ~0x100u);
    io->write32(io->ctx, b + 0x800, 2);
    io->delay_us(io->ctx, 2);
    io->write32(io->ctx, b + 0x800, 0);
    io->write32(io->ctx, b + 0x540, 0x001f0000u);
    io->write32(io->ctx, b + 0x810, 0);
    io->write32(io->ctx, b + 0x800, 0x00050201u);
    for (unsigned i = 0; i < polls; ++i) {
        if ((io->read32(io->ctx, b + 0x840) & 0x300u) == 0x100u) {
            io->write32(io->ctx, b + 0x804, 0x88000000u);
            io->write32(io->ctx, b + 0x808, 0x29000010u);
            io->write32(io->ctx, b + 0x80c, 0x09000004u);
            return 0;
        }
        io->delay_us(io->ctx, 1);
    }
    return -2;
}

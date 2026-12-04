#ifndef RK3588_EMMC_H
#define RK3588_EMMC_H
#include <stdint.h>

#define RK3588_EMMC_BASE 0xfe2e0000u

/* 仅恢复原厂 v1.11 的 SoC 级 IO/时钟/PHY 操作。
 * 调用者负责提供 MMIO、延时和正确的执行环境；尚未接入启动流程。 */
struct rk3588_emmc_io {
    void *ctx;
    uint32_t (*read32)(void *, uint32_t);
    void (*write32)(void *, uint32_t, uint32_t);
    void (*delay_us)(void *, uint32_t);
};

struct rk3588_emmc_clock {
    uint32_t source;
    uint32_t divider;
    uint32_t cru_value;
};

/* 0: 已生成配置；1: 原厂零频率直接返回，不写寄存器；-1: 参数错误。 */
int rk3588_emmc_clock_plan(uint32_t hz, struct rk3588_emmc_clock *out);
int rk3588_emmc_iomux(const struct rk3588_emmc_io *io);
int rk3588_emmc_clock_set(const struct rk3588_emmc_io *io, uint32_t hz);
/* -2: DLL 状态等待超时。原厂无界等待改为调用方指定上限。 */
int rk3588_emmc_phy_set(const struct rk3588_emmc_io *io, uint32_t hz, uint32_t timing,
                        unsigned polls);
int rk3588_emmc_hs200_phy(const struct rk3588_emmc_io *io, unsigned polls);
#endif

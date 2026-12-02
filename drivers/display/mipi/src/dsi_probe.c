#include "rk3588_display.h"

int rk3588_dsi_snapshot(unsigned port, int ready, display_read32 read, display_report report,
                        void *ctx)
{
    static const struct
    {
        const char *name;
        uint32_t offset;
    } regs[] = {
        {"PWR_UP", DSI2_POWER},
        {"SOFT_RESET", DSI2_RESET},
        {"MODE_CTRL", DSI2_MODE_CONTROL},
        {"MODE_STATUS", DSI2_MODE_STATUS},
        {"CORE_STATUS", DSI2_CORE_STATUS},
        {"PHY_MODE_CFG", DSI2_PHY_MODE},
        {"PHY_CLK_CFG", DSI2_PHY_CLOCK},
    };
    uintptr_t base;
    if (port > 1 || !read || !report)
        return -1;
    if (!ready)
        return -2;
    base = port ? RK3588_DSI1_BASE : RK3588_DSI0_BASE;
    for (size_t i = 0; i < sizeof(regs) / sizeof(regs[0]); ++i)
    {
        uint32_t value = 0;
        uintptr_t addr = base + regs[i].offset;
        int rc = read(ctx, addr, &value);
        report(ctx, regs[i].name, addr, value, rc);
        if (rc)
            return rc;
    }
    return 0;
}

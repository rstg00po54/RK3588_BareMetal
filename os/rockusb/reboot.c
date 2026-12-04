#include "reboot.h"
#include "runtime.h"
#include "log.h"

/* Reset output path from Rockchip TF-A RK3588 system_reset_init().
 * PMU1GRF/SGRF and IOC use high-half write masks; CRU_GLB_RST_CON
 * is ordinary R/W. Configure only reset-related fields, not watchdog
 * or thermal reset source enables. No PMIC register writes.
 * On LubanCat-4 schematic TSADC_SHUT connects to nPOR/PMIC RESETB.
 * Board-level result still requires hardware validation. */
static int reset_route(uintptr_t addr, uint32_t mask, uint32_t value) {
    uint32_t before = loader_mmio_read32(addr);
    rockusb_log_val("reboot route before ", ((uint64_t)addr << 32) | before);
    loader_mmio_write32(addr, (mask << 16) | (value & mask));
    barrier();
    uint32_t after = loader_mmio_read32(addr);
    rockusb_log_val("reboot route after ", ((uint64_t)addr << 32) | after);
    return (after & mask) == (value & mask);
}

void rockusb_system_reboot(void) {
    const uintptr_t rst_con = 0xfd7c0c10UL;
    const uint32_t pmu_first = (1u << 3) | (1u << 2);
    uint32_t old = loader_mmio_read32(rst_con);
    rockusb_log_val("reboot CRU_GLB_RST_CON before ", old);
    loader_mmio_write32(rst_con, old | pmu_first);
    barrier();
    uint32_t got = loader_mmio_read32(rst_con);
    rockusb_log_val("reboot CRU_GLB_RST_CON after ", got);
    if (got != (old | pmu_first) ||
        !reset_route(0xfd58a004UL, 0xffffu, 0xffffu) ||
        !reset_route(0xfd582000UL, 0x0007u, 0x0007u) ||
        !reset_route(0xfd58a01cUL, 0x3000u, 0x3000u) ||
        !reset_route(0xfd582038UL, 0x0020u, 0x0020u) ||
        !reset_route(0xfd5f0000UL, 0x00f0u, 0x0020u)) {
        rockusb_log_msg("reboot: reset routing readback failed; use RESET button\n");
        return;
    }
    rockusb_log_msg("reboot: first global reset + PMU + reset output\n");
    delay(50);
    barrier();
    loader_mmio_write32(0xfd7c0c08UL, 0xfdb9u);
    barrier();
    delay(1000);
    rockusb_log_msg("reboot: reset did not occur; power cycle required\n");
}


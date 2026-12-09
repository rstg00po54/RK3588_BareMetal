#include <stdint.h>
#include "smp_probe.h"
#include "log/log.h"

/* RK3588 PMU/GRF/CRU offsets from Rockchip's upstream TF-A platform.
 * Snapshot only: do not release reset, trigger events or change power state. */
#define PMU2_CPU_AUTO_PWR(n) (0xfd8d8010UL + 4UL * (n))
#define PMU2_CLUSTER_ST      0xfd8d8080UL
#define SYSGRF_SOC_STATUS3   0xfd58c38cUL
#define BIGCORE0_RST_CON0    0xfd810a00UL
#define BIGCORE1_RST_CON0    0xfd812a00UL
#define ROM_MAILBOX_MAGIC    0xff000004UL
#define ROM_MAILBOX_ENTRY    0xff000008UL
#define PMU0SGRF_SOC_CON2    0xfd580008UL

static uint32_t read32(uintptr_t addr)
{
    return *(volatile const uint32_t *)addr;
}

void smp_info(void)
{
    uint64_t el, mpidr, midr, sctlr;
    __asm__ volatile("mrs %0, CurrentEL; mrs %1, MPIDR_EL1; mrs %2, MIDR_EL1"
                     : "=r"(el), "=r"(mpidr), "=r"(midr));
    os_log_val("SMP CurrentEL ", el >> 2);
    os_log_val("SMP MPIDR_EL1 ", mpidr);
    os_log_val("SMP MIDR_EL1 ", midr);
    if (el != 12) {
        os_log_msg("SMP probe refused: not EL3\n");
        return;
    }
    __asm__ volatile("mrs %0, SCTLR_EL3" : "=r"(sctlr));
    os_log_val("SMP SCTLR_EL3 ", sctlr);
    if (sctlr & 5u) {
        os_log_msg("SMP probe refused: MMU or DCache enabled\n");
        return;
    }
    __asm__ volatile("dsb sy" ::: "memory");
    uint32_t pd = read32(PMU2_CLUSTER_ST);
    uint32_t st = read32(SYSGRF_SOC_STATUS3);
    os_log_val("SMP PMU2_CLUSTER_ST ", pd);
    os_log_val("SMP SYSGRF_SOC_STATUS3 ", st);
    os_log_val("SMP BIGCORE0_RST_CON0 ", read32(BIGCORE0_RST_CON0));
    os_log_val("SMP BIGCORE1_RST_CON0 ", read32(BIGCORE1_RST_CON0));
    os_log_val("SMP PMU0SGRF_SOC_CON2 ", read32(PMU0SGRF_SOC_CON2));
    os_log_val("SMP ROM_MAILBOX_MAGIC ", read32(ROM_MAILBOX_MAGIC));
    os_log_val("SMP ROM_MAILBOX_ENTRY ", read32(ROM_MAILBOX_ENTRY));
    for (unsigned i = 0; i < 8; ++i) {
        os_log_dec("SMP CPU ", i, i < 4 ? " A55" : " A76");
        os_log_dec("  PD_DOWN ", (pd >> i) & 1u, "");
        os_log_dec("  WFE ", (st >> i) & 1u, "");
        os_log_dec("  WFI ", (st >> (i + 8)) & 1u, "");
        os_log_val("  AUTO_PWR_CON ", read32(PMU2_CPU_AUTO_PWR(i)));
    }
    os_log_msg("SMP snapshot complete (read-only; not online test)\n");
}

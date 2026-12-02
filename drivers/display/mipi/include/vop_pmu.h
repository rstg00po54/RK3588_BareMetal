/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef VOP_PMU_H
#define VOP_PMU_H
#include <stdint.h>
enum vop_pmu_step {
    VOP_PMU_CHECK,
    VOP_PMU_REQUEST,
    VOP_PMU_CHAIN,
    VOP_PMU_MEM_OFF,
    VOP_PMU_MEM_ON,
    VOP_PMU_REPAIR,
    VOP_PMU_IDLE_REQ,
    VOP_PMU_IDLE_ACK,
    VOP_PMU_IDLE_STATUS,
    VOP_PMU_FINAL,
    VOP_PMU_DONE
};
struct vop_pmu_io {
    void *ctx;
    int (*read)(void *, uintptr_t, uint32_t *);
    int (*write)(void *, uintptr_t, uint32_t);
    void (*delay_us)(void *, unsigned);
    /* Caller guarantees stable parent clocks, exclusive cold-domain ownership,
    no active DMA, no suspend/DVFS/firmware race, PMU access and known QoS. */
    int authorized;
};
struct vop_pmu_result {
    enum vop_pmu_step step;
    uintptr_t address;
    uint32_t value;
    unsigned writes, wait_us;
    int memory_cycle, already_on;
};
/* 0=success, -1=invalid/unauthorized, -2=I/O, -3=timeout,
 * -4=inconsistent initial/final state. No forced power-off after failure.
 * Clocks must remain enabled until caller independently establishes recovery.
 * Does not restore QoS, configure display clocks, or authorize VOP MMIO. */
int vop_pmu_power_on(const struct vop_pmu_io *, struct vop_pmu_result *);
#endif

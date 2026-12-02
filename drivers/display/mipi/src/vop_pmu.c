// SPDX-License-Identifier: GPL-2.0-only
/* RK3588 power sequencing derived from Linux drivers/pmdomain/rockchip/pm-domains.c.
 * See docs/stage14.md for source and scope. */
#include "vop_pmu.h"
#define PWR 0xfd8d8150u
#define MEM_PWR 0xfd8d81a4u
#define CHAIN 0xfd8d81f0u
#define MEM 0xfd8d81f8u
#define REPAIR 0xfd8d8290u
#define REQ 0xfd8d810cu
#define ACK 0xfd8d8118u
#define IDLE 0xfd8d8120u
#define GATES 0xfd7c08d0u
#define PD (1u << 1)
#define MS (1u << 25)
#define RS (1u << 16)
#define BUS ((1u << 13) | (1u << 14))
#define ROOTS ((1u << 0) | (1u << 2) | (1u << 3) | (1u << 9))
static int read_reg(const struct vop_pmu_io *io, struct vop_pmu_result *r, uintptr_t addr,
                    uint32_t *val)
{
    r->address = addr;
    if (io->read(io->ctx, addr, val))
        return -2;
    r->value = *val;
    return 0;
}
static int write_reg(const struct vop_pmu_io *io, struct vop_pmu_result *r, uintptr_t addr,
                     uint32_t val)
{
    r->address = addr;
    r->value = val;
    r->writes++;
    return io->write(io->ctx, addr, val) ? -2 : 0;
}
static int wait_reg(const struct vop_pmu_io *io, struct vop_pmu_result *r, enum vop_pmu_step step,
                    uintptr_t addr, uint32_t mask, uint32_t want)
{
    r->step = step;
    for (unsigned i = 0;; i++)
    {
        uint32_t val;
        int rc = read_reg(io, r, addr, &val);
        if (rc)
            return rc;
        if ((val & mask) == want)
            return 0;
        if (i == 10000)
            return -3;
        io->delay_us(io->ctx, 1);
        r->wait_us++;
    }
}
static int final_check(const struct vop_pmu_io *io, struct vop_pmu_result *r)
{
    uint32_t val;
    r->step = VOP_PMU_FINAL;
    const uintptr_t a[] = {PWR, REPAIR, MEM, REQ, ACK, IDLE, GATES};
    const uint32_t masks[] = {PD, RS, MS, BUS, BUS, BUS, ROOTS};
    const uint32_t want[] = {0, RS, 0, 0, 0, 0, 0};
    for (unsigned i = 0; i < 7; i++)
    {
        int rc = read_reg(io, r, a[i], &val);
        if (rc)
            return rc;
        if ((val & masks[i]) != want[i])
            return -4;
    }
    r->step = VOP_PMU_DONE;
    return 0;
}
int vop_pmu_power_on(const struct vop_pmu_io *io, struct vop_pmu_result *r)
{
    if (!r)
        return -1;
    *r = (struct vop_pmu_result){0};
    if (!io || !io->authorized || !io->read || !io->write || !io->delay_us)
        return -1;
    uint32_t val, pwr, repair, mem, req, ack, idle;
    int rc;
    if ((rc = read_reg(io, r, GATES, &val)))
        return rc;
    if (val & ROOTS)
        return -4;
    if ((rc = read_reg(io, r, PWR, &pwr)) || (rc = read_reg(io, r, REPAIR, &repair)) ||
        (rc = read_reg(io, r, MEM, &mem)) || (rc = read_reg(io, r, REQ, &req)) ||
        (rc = read_reg(io, r, ACK, &ack)) || (rc = read_reg(io, r, IDLE, &idle)))
        return rc;
    if (repair & RS)
    {
        r->already_on = 1;
        return final_check(io, r);
    }
    /* Only accept a stable powered-off, fully idle domain. Reject partial states. */
    if (!(pwr & PD) || ((req & BUS) != 0 && (req & BUS) != BUS) || (ack & BUS) != BUS ||
        (idle & BUS) != BUS)
        return -4;
    r->step = VOP_PMU_REQUEST;
    if ((rc = write_reg(io, r, PWR, PD << 16)))
        return rc;
    if (!(mem & MS))
    {
        r->memory_cycle = 1;
        if ((rc = wait_reg(io, r, VOP_PMU_CHAIN, CHAIN, MS, MS)))
            return rc;
        io->delay_us(io->ctx, 20);
        r->wait_us += 20;
        r->step = VOP_PMU_MEM_OFF;
        if ((rc = write_reg(io, r, MEM_PWR, (PD << 16) | PD)))
            return rc;
        if ((rc = wait_reg(io, r, VOP_PMU_MEM_OFF, MEM, MS, MS)))
            return rc;
        r->step = VOP_PMU_MEM_ON;
        if ((rc = write_reg(io, r, MEM_PWR, PD << 16)))
            return rc;
        if ((rc = wait_reg(io, r, VOP_PMU_MEM_ON, MEM, MS, 0)))
            return rc;
    }
    if ((rc = wait_reg(io, r, VOP_PMU_REPAIR, REPAIR, RS, RS)))
        return rc;
    if ((rc = wait_reg(io, r, VOP_PMU_MEM_ON, MEM, MS, 0)))
        return rc;
    r->step = VOP_PMU_IDLE_REQ;
    if ((rc = write_reg(io, r, REQ, BUS << 16)))
        return rc;
    if ((rc = wait_reg(io, r, VOP_PMU_IDLE_ACK, ACK, BUS, 0)))
        return rc;
    if ((rc = wait_reg(io, r, VOP_PMU_IDLE_STATUS, IDLE, BUS, 0)))
        return rc;
    return final_check(io, r);
}

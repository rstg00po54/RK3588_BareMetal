// SPDX-License-Identifier: GPL-2.0-only
/* Register definitions cross-checked against vendor U-Boot and Linux Rockchip IOMMU. */
#include "vop_mmu.h"
#define VP(n) (0xfdd90c00u + 0x100u * (n))
#define MMU(n) (0xfdd97e00u + 0x100u * (n))
#define SAFE_MASK (VOP_MMU_FAULT | VOP_MMU_STALL | VOP_MMU_IDLE | VOP_MMU_REPLAY_EMPTY)
#define SAFE_VALUE (VOP_MMU_IDLE | VOP_MMU_REPLAY_EMPTY)
int vop_mmu_snapshot(const struct display_cru_io *io, struct vop_mmu_snapshot *out)
{
    if (!io || !io->authorized || !io->read || !out)
        return -1;
    struct vop_mmu_snapshot s = {0};
    for (unsigned i = 0; i < 4; i++)
    {
        if (io->read(io->ctx, VP(i), &s.vp_ctrl[i]))
            return -2;
        if (!(s.vp_ctrl[i] & (1u << 31)))
            s.active_vps |= 1u << i;
    }
    for (unsigned i = 0; i < 2; i++)
    {
        if (io->read(io->ctx, MMU(i) + 4, &s.status[i]))
            return -2;
        if ((s.status[i] & SAFE_MASK) != SAFE_VALUE)
            s.unsafe_mmus |= 1u << i;
        if (s.status[i] & VOP_MMU_FAULT)
            if (io->read(io->ctx, MMU(i) + 12, &s.fault_addr[i]))
                return -2;
    }
    *out = s;
    return 0;
}
int vop_mmu_disable_paging(const struct vop_mmu_io *io, struct vop_mmu_snapshot *out)
{
    if (!io || !out || !io->bus.write || !io->delay_us || !io->dma_quiesced)
        return -1;
    int rc = vop_mmu_snapshot(&io->bus, out);
    if (rc)
        return rc;
    if (out->active_vps || out->unsafe_mmus)
        return -4;
    for (unsigned i = 0; i < 2; i++)
    {
        if (!(out->status[i] & VOP_MMU_PAGING))
            continue;
        if (io->bus.write(io->bus.ctx, MMU(i) + 8, 1))
            return -2;
        for (unsigned t = 0;; t++)
        {
            rc = vop_mmu_snapshot(&io->bus, out);
            if (rc)
                return rc;
            if (out->active_vps || out->unsafe_mmus)
                return -4;
            if (!(out->status[i] & VOP_MMU_PAGING))
                break;
            if (t == 1000)
                return -3;
            io->delay_us(io->bus.ctx, 1);
        }
    }
    return (out->status[0] | out->status[1]) & VOP_MMU_PAGING ? -4 : 0;
}

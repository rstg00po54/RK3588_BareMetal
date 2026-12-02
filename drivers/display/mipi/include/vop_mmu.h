/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef VOP_MMU_H
#define VOP_MMU_H
#include "display_cru.h"
enum vop_mmu_bits
{
    VOP_MMU_PAGING = 1u,
    VOP_MMU_FAULT = 2u,
    VOP_MMU_STALL = 4u,
    VOP_MMU_IDLE = 8u,
    VOP_MMU_REPLAY_EMPTY = 16u
};
struct vop_mmu_snapshot
{
    uint32_t vp_ctrl[4], status[2], fault_addr[2];
    unsigned active_vps, unsafe_mmus;
};
struct vop_mmu_io
{
    struct display_cru_io bus;
    void (*delay_us)(void *, unsigned);
    /* Must verify all scanout and writeback producers stopped, not just standby bits. */
    int dma_quiesced;
};
/* Only after VOP power/clock/reset and MMIO mapping verified. */
int vop_mmu_snapshot(const struct display_cru_io *, struct vop_mmu_snapshot *);
/* Paging disable only with both MMUs idle, replay empty, no fault/stall,
 * all VPs in standby, and independent DMA quiescence confirmation.
 * Does not force reset, clear faults, configure page tables, or stop DMA. */
int vop_mmu_disable_paging(const struct vop_mmu_io *, struct vop_mmu_snapshot *);
#endif

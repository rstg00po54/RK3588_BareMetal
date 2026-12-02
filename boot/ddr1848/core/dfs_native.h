#ifndef DFS_NATIVE_H
#define DFS_NATIVE_H
#include "dfs_prepare.h"
/* Original-address SRAM and MMIO backend. Header points to a mapped copy
 * of original table at 115d0. Caller owns remaining unresolved helpers. */
typedef struct
{
    const dfs_prepare_io *base;
    void (*delay)(void *, uint32_t);
    uint64_t header;
    uint32_t ref_hz, polls;
    uint32_t last_failed;
} dfs_native;
/* 0 on success; -1 invalid, -2 timeout/algorithm failure, -3 missing helper.
 * Never continue a transition after a failed call. */
int dfs_native_call(dfs_native *, uint32_t, const uint64_t[6], uint64_t *);
int dfs_native_pretraining(dfs_native *, const dfs_prepare_mem *, uint32_t freq, uint32_t bank,
                           dfs_prepare_plan *, dfs_pretrain_result *);
/* Checked high-frequency LP4/4X composition, 1848 MHz only, H+F8=0.
 * Records are caller-owned SRAM; target is invalidated before hardware writes.
 * No rollback. On error after stage 0, require cold restart.
 * stage 0 validation, 1 pretraining (channel field is slot), 2 training,
 * 3 post, 4 snapshot, 5 complete. Not a full original-function reproduction. */
typedef struct
{
    unsigned stage, channel;
    int error;
    uint32_t helper;
} dfs_high_result;
int dfs_native_high(dfs_native *, const dfs_prepare_mem *, uint32_t freq, uint32_t bank,
                    uint32_t records[4][532], dfs_high_result *);
/* Cold LP4/4X mode0/1, bank0, 528 or 1848 MHz, H+100=0. */
int channel_native_lp4(dfs_native *, uint64_t h, uint64_t r, unsigned mode);
#endif

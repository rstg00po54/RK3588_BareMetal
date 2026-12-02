#ifndef DFS_PREPARE_H
#define DFS_PREPARE_H
#include <stdint.h>
#include "dfs_transition.h"
/* Memory callbacks cover both SRAM and MMIO; read64 is SRAM-only. Helpers use
 * original argument order. This is an orchestration layer, not a physical backend. */
typedef struct
{
    void *ctx;
    uint32_t (*read)(void *, uint64_t);
    void (*write)(void *, uint64_t, uint32_t);
    uint64_t (*read64)(void *, uint64_t);
    int (*helper)(void *, uint32_t, const uint64_t[6], uint64_t *);
} dfs_prepare_io;
typedef struct
{
    uint64_t h, active_r, work_r, p, t;
} dfs_prepare_mem;
typedef struct
{
    uint32_t freq, type, bank, selector, pllbank;
    uint64_t row;
} dfs_prepare_plan;
/* 7610..776c. -2 invalid inputs, -3 helper failure, -4 selector 3 rejected.
 * Original generator return is ignored; this implementation checks helper errors. */
int dfs_prepare_global(const dfs_prepare_io *, const dfs_prepare_mem *, uint32_t freq,
                       uint32_t bank, dfs_prepare_plan *);
/* 7770..79fc, including 7fc0 and 8088. 1 means absent entry. */
int dfs_prepare_channel(const dfs_prepare_io *, const dfs_prepare_mem *, const dfs_prepare_plan *,
                        unsigned slot, dfs_transition_cfg *, uint32_t *saved_phy);
/* Checked integration of parameter preparation + each channel's preparation
 * and direct self-refresh transition. Stage 0 global, 1 channel setup, 2
 * transition, 3 complete; no training or snapshot yet. Failure is terminal. */
typedef struct
{
    unsigned stage, slot;
    int error;
} dfs_pretrain_result;
int dfs_switch_pretraining(const dfs_prepare_io *, const dfs_prepare_mem *,
                           void (*delay)(void *, uint32_t), uint32_t freq, uint32_t bank,
                           unsigned polls, dfs_prepare_plan *, dfs_pretrain_result *);
#endif

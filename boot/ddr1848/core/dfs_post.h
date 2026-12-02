#ifndef DFS_POST_H
#define DFS_POST_H
#include "dfs_prepare.h"
/* Native bodies for CCB4, B98C and CD78. H and R are original ABI objects.
 * Timeout stops in partial hardware state; caller must not proceed. */
int dfs_state_save(const dfs_prepare_io *, uint64_t h, unsigned ch, uint64_t r, unsigned polls);
int dfs_post_timing(const dfs_prepare_io *, uint64_t h, unsigned ch, uint64_t r, uint32_t *value);
int dfs_state_restore(const dfs_prepare_io *, uint64_t h, unsigned ch, uint64_t r);
/* 83f4..8574 plus 88e0..8964, LP4/4X only. Header is original 115d0.
 * 16c0, 22d4, 3af4 through helper ABI.  CD78/B98C execute directly.
 * Returns on first helper error (intentional checked divergence). */
int dfs_post_channels(const dfs_prepare_io *, const dfs_prepare_mem *, const dfs_prepare_plan *,
                      uint64_t header);
/* Same V23 pretraining API, but CCB4 now executes the recovered state-save
 * body, not the caller hook. Other setup helpers are still externally wired. */
int dfs_switch_pretraining_state(const dfs_prepare_io *, const dfs_prepare_mem *,
                                 void (*delay)(void *, uint32_t), uint32_t freq, uint32_t bank,
                                 unsigned polls, dfs_prepare_plan *, dfs_pretrain_result *);
#endif

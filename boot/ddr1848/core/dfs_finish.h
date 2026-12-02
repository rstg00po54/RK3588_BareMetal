#ifndef DFS_FINISH_H
#define DFS_FINISH_H
#include "dfs_snapshot.h"
/* 8714..8814. All four 0x850-byte records must be writable, even
 * when saving only bank zero. work is the 0x358-byte DFS working R.
 * Uses physical channel ID, not active-list slot. */
int dfs_save_training_tail(const dfs_io *, const uint64_t phy[4], const uint32_t active[4],
                           const uint32_t work[214], unsigned bank, uint32_t records[4][532]);
/* Compose 8574..88c8, original snapshot stages. Does not execute the
 * preceding post-training hardware cleanup. Call only after that succeeds. */
int dfs_finalize_record(const dfs_io *, const uint64_t phy[4], uint64_t pll0, uint64_t cru,
                        uint32_t ref_hz, const uint32_t active[4], const uint32_t work[214],
                        unsigned bank, uint32_t records[4][532]);
#endif

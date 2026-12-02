#ifndef DFS_DISPATCH_H
#define DFS_DISPATCH_H
#include <stdint.h>
typedef int (*dfs_train_cb)(void *ctx, uint64_t h, uint32_t ch, uint32_t rank, uint64_t r,
                            uint32_t bank, uint32_t slot, uint32_t mask, uint32_t arg7,
                            uint32_t arg8);
typedef int (*dfs_finalize_cb)(void *ctx, uint64_t r);
/* Original scheduling slice 8254..83f4. Callbacks must implement the original ABI.
 * Returns 0 after scheduling, not a PHY training success indication. */
int dfs_schedule(void *ctx, dfs_train_cb train, dfs_finalize_cb finalize, uint64_t h, uint64_t r,
                 const uint32_t active[4], const uint32_t ranks[4], uint32_t bank, uint32_t slot,
                 uint32_t flag_f8);
#endif

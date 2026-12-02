#ifndef DFS_TRAINING_H
#define DFS_TRAINING_H
#include "training_high_dispatch.h"
#include "dfs_dispatch.h"
/* Four independent I/O contexts; mode and bank refer to original w4/w5 respectively. */
struct dfs_training_channel {
    struct cold_io io;
    unsigned rank_count;
    uint32_t stored;
    struct training_async_state state;
};
struct dfs_training_result {
    unsigned phase, channel;
    int error;
};
/* Checked adapter: stops at first training error, unlike vendor scheduler.
 * No physical backend; requires prior DFS clock/controller preparation. */
int dfs_training_checked(struct dfs_training_channel channels[4], const uint32_t active[4],
                         unsigned freq, unsigned mode, unsigned bank, unsigned polls,
                         struct dfs_training_result *result);
#endif

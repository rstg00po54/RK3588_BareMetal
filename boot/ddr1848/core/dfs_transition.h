#ifndef DFS_TRANSITION_H
#define DFS_TRANSITION_H
#include <stdint.h>
/* 75d8 slice 7a00..8224, LPDDR4/4X. Addresses supplied by caller.
 * cb2c/cb5c implement controller port gating and restoration; commit and mrw
 * are original helper ABIs, with checked negative return. No physical backend. */
typedef struct
{
    void *ctx;
    uint32_t (*read)(void *, uint64_t);
    void (*write)(void *, uint64_t, uint32_t);
    void (*delay)(void *, uint32_t);
    int (*helper)(void *, uint32_t, const uint64_t[4], uint32_t *);
} dfs_transition_io;
typedef struct
{
    uint64_t ctl, phy, phycru, grf;
    uint32_t ch, bank, selector, pllbank, row_byte1;
} dfs_transition_cfg;
int dfs_transition_lp4(const dfs_transition_io *, const dfs_transition_cfg *, unsigned polls);
/* Same transition with the four helper bodies implemented locally. The input
 * helper is ignored. Bounded polling and checked errors are intentional changes. */
int dfs_transition_direct(const dfs_transition_io *, const dfs_transition_cfg *, unsigned polls);
#endif

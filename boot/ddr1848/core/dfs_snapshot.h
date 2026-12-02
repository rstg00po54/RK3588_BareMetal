#ifndef DFS_SNAPSHOT_H
#define DFS_SNAPSHOT_H
#include <stdint.h>
#include <stddef.h>
typedef uint32_t (*dfs_read)(void *, uint64_t);
typedef void (*dfs_write)(void *, uint64_t, uint32_t);
typedef struct
{
    dfs_read read;
    dfs_write write;
    void *ctx;
} dfs_io;
/* A single 0x850-byte frequency record. Rank count limited to 0..2. */
int dfs_phy_snapshot(const dfs_io *io, uint64_t phy, uint32_t ch, uint32_t ranks, uint32_t *record);
int dfs_finish_geometry(uint32_t *record, const uint32_t *geometry, const uint32_t active[4]);
/* 8574..8710, clock snapshot and 11 PHY register tuples; reference clock supplied in Hz. */
int dfs_clock_snapshot(const dfs_io *io, uint64_t phy, uint64_t pll, uint64_t cru, uint32_t ref_hz,
                       uint32_t ranks0, uint32_t *record);
#endif

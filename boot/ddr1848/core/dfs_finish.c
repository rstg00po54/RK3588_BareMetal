#include "dfs_finish.h"
int dfs_save_training_tail(const dfs_io *io, const uint64_t phy[4], const uint32_t active[4],
                           const uint32_t work[214], unsigned bank, uint32_t records[4][532])
{
    if (!io || !io->read || !io->write || !phy || !active || !work || !records || bank > 3 ||
        !phy[0])
        return -2;
    unsigned used = 0;
    for (unsigned i = 0; i < 4; i++)
    {
        unsigned c = active[i];
        if (c == 15)
            continue;
        if (c > 3 || (used & (1u << c)) || !phy[c] || work[27 * c] > 2)
            return -2;
        used |= 1u << c;
    }
    if (!used)
        return -2;
    uint32_t *d = records[bank];
    d[0x124 / 4] = io->read(io->ctx, phy[0] + 4) & 0x400000;
    d[0x128 / 4] = work[0x244 / 4];
    for (unsigned i = 0; i < 4; i++)
        d[0x140 / 4 + i] = work[0x1c4 / 4 + i];
    for (unsigned i = 0; i < 20; i++)
        d[0x150 / 4 + i] = work[0x1d4 / 4 + i];
    for (unsigned i = 0; i < 4; i++)
    {
        unsigned c = active[i];
        if (c == 15)
            continue;
        d[0x114 / 4 + c] = (work[0x2c8 / 4 + c] & 255u) | ((work[0x2d8 / 4 + c] & 255u) << 8);
        if (!bank)
            for (unsigned j = 0; j < 4; j++)
                records[j][(0x1a0 + 0x17c * c) / 4] = io->read(io->ctx, phy[c] + 0xb4) >> 21;
        int rc = dfs_phy_snapshot(io, phy[c], c, work[27 * c], d);
        if (rc)
            return rc;
    }
    return 0;
}
int dfs_finalize_record(const dfs_io *io, const uint64_t phy[4], uint64_t pll0, uint64_t cru,
                        uint32_t ref_hz, const uint32_t active[4], const uint32_t work[214],
                        unsigned bank, uint32_t records[4][532])
{
    if (!io || !io->read || !io->write || !phy || !active || !work || !records || bank > 3 ||
        !phy[0] || !pll0 || !cru || !ref_hz)
        return -2;
    unsigned used = 0;
    for (unsigned i = 0; i < 4; i++)
    {
        unsigned c = active[i];
        if (c == 15)
            continue;
        if (c > 3 || (used & (1u << c)) || !phy[c] || work[27 * c] > 2)
            return -2;
        used |= 1u << c;
    }
    if (!used)
        return -2;
    int rc = dfs_clock_snapshot(io, phy[0], pll0, cru, ref_hz, work[0], records[bank]);
    if (rc)
        return rc;
    rc = dfs_save_training_tail(io, phy, active, work, bank, records);
    if (rc)
        return rc;
    return dfs_finish_geometry(records[bank], work, active);
}

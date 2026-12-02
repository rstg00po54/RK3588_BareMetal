#ifndef VENDOR1848_LATE_CHANNEL_H
#define VENDOR1848_LATE_CHANNEL_H
#include "vendor1848_late_entry.h"
#include "vendor1848_scan.h"
#include "vendor1848_delay.h"
/* Explicit caller-confirmed original gate bits. No inference from frequency.
 * A58C selects PHY VREF; AD24 selects DRAM VREF. Mixed gate paths are
 * deliberately unsupported by this adapter until their final application
 * paths are separately verified. */
enum vendor1848_late_gate
{
    VENDOR1848_PHY_VREF = 1,
    VENDOR1848_DRAM_VREF = 2
};
enum vendor1848_late_stage
{
    V1848_INVALID = 0,
    V1848_ENTRY,
    V1848_PHY_SCAN,
    V1848_DRAM_SCAN,
    V1848_APPLY,
    V1848_DELAY,
    V1848_RESTORE,
    V1848_DONE
};
struct vendor1848_late_result
{
    enum vendor1848_late_stage stage;
    unsigned gates;
    int error;
    struct vendor1848_late_entry_result entry;
    struct vendor1848_phy_result phy;
    struct vendor1848_scan_result dram;
    struct vendor1848_delay_result delay;
};
/* Callback-only narrow cold 1848 LP4X path: one rank, bank zero,
 * identity channel mapping. Entry must be at the original A2B8 save
 * point with the preceding 50BC/late setup complete. Gate values must
 * come from a verified original path, not a guessed board default.
 * Any failure after entering requires a cold restart; do not restore
 * partial training state or continue to other channels. */
int vendor1848_late_channel(dfs_native *, uint64_t h, uint64_t r, unsigned ch, unsigned gates,
                            struct vendor1848_late_result *);
#endif

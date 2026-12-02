#include "vendor1848_late_channel.h"
#include "dfs_post.h"
#define STEP(st, call)                                                                             \
    do                                                                                             \
    {                                                                                              \
        out->stage = (st);                                                                         \
        out->error = (call);                                                                       \
        if (out->error)                                                                            \
            return out->error;                                                                     \
    } while (0)
int vendor1848_late_channel(dfs_native *s, uint64_t h, uint64_t r, unsigned ch, unsigned gates,
                            struct vendor1848_late_result *out)
{
    if (!out)
        return -1;
    *out = (struct vendor1848_late_result){0};
    out->gates = gates;
    if (!s || !s->base || !s->base->read || !s->base->write || !s->base->read64 || !s->delay ||
        !s->polls || !s->header || s->ref_hz != 24000000 || !h || !r || ch >= 4 ||
        (gates != 0 && gates != 3))
        return out->error = -1;
    /* Entry validates type/rank/frequency/bank/descriptors before MMIO. */
    STEP(V1848_ENTRY, vendor1848_late_entry(s, h, r, ch, &out->entry));
    if (gates == 3)
    {
        STEP(V1848_PHY_SCAN, vendor1848_phy_scan(s, h, r, ch, &out->phy));
        STEP(V1848_DRAM_SCAN, vendor1848_dram_scan(s, h, r, ch, &out->dram));
        STEP(V1848_APPLY, vendor1848_apply_vref(s, h, r, ch, &out->phy, &out->dram));
    }
    STEP(V1848_DELAY, vendor1848_delay_scan(s, h, r, ch, &out->delay));
    STEP(V1848_RESTORE, dfs_state_restore(s->base, h, ch, r));
    out->stage = V1848_DONE;
    return 0;
}
#undef STEP

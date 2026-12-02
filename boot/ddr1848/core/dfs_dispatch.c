#include "dfs_dispatch.h"
int dfs_schedule(void *ctx, dfs_train_cb train, dfs_finalize_cb finalize, uint64_t h, uint64_t r,
                 const uint32_t active[4], const uint32_t ranks[4], uint32_t bank, uint32_t slot,
                 uint32_t flag_f8)
{
    static const uint32_t masks[] = {0x10, 0x10, 8, 8};
    static const uint32_t args[] = {0x100, 1, 0, 0x201};
    if (!train || !active || !ranks || (flag_f8 == 1 && !finalize))
        return -1;
    for (unsigned i = 0; i < 4; i++)
        if (active[i] != 15 && active[i] >= 4)
            return -1;
    for (unsigned phase = 0; phase < 4; phase++)
    {
        for (unsigned i = 0; i < 4; i++)
        {
            uint32_t ch = active[i];
            if (ch == 15)
                continue;
            /* Vendor disregards the callback return in this specific slice. */
            (void)train(ctx, h, ch, ranks[ch] == 2 ? 3 : 0, r, bank, slot, masks[phase], 1,
                        args[phase]);
        }
    }
    if (flag_f8 == 1)
        (void)finalize(ctx, r);
    return 0;
}

#include "dfs_training.h"
int dfs_training_checked(struct dfs_training_channel channels[4], const uint32_t active[4],
                         unsigned freq, unsigned mode, unsigned bank, unsigned polls,
                         struct dfs_training_result *result)
{
    static const unsigned masks[] = {16, 16, 8, 8}, args[] = {0x100, 1, 0, 0x201};
    unsigned used = 0;
    if (!channels || !active || !result || freq <= 1065 || mode > 3 || bank > 3 || !polls)
        return -3;
    *result = (struct dfs_training_result){0, 15, 0};
    for (unsigned i = 0; i < 4; i++)
    {
        unsigned ch = active[i];
        if (ch == 15)
            continue;
        if (ch >= 4 || (used & (1u << ch)) || channels[ch].rank_count < 1 ||
            channels[ch].rank_count > 2 || channels[ch].state.stage || !channels[ch].io.read ||
            !channels[ch].io.write || !channels[ch].io.delay)
            return -3;
        used |= 1u << ch;
    }
    if (!used)
        return -3;
    for (unsigned p = 0; p < 4; p++)
        for (unsigned i = 0; i < 4; i++)
        {
            unsigned ch = active[i];
            if (ch == 15)
                continue;
            struct dfs_training_channel *c = &channels[ch];
            int rc = training_high_async(&c->io, freq, c->rank_count == 2 ? 3 : 0, mode, bank,
                                         masks[p], args[p], polls, 1, c->stored, &c->state);
            if (rc)
            {
                *result = (struct dfs_training_result){p, ch, rc};
                return rc;
            }
        }
    result->phase = 4;
    return 0;
}

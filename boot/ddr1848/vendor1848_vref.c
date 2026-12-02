#include "vendor1848_vref.h"
int vendor1848_vref_select(const struct vendor1848_vref_row *rows, unsigned count, unsigned ranks,
                           struct vendor1848_vref_result *out)
{
    if (!out)
        return -1;
    *out = (struct vendor1848_vref_result){0};
    if (!rows || !count || count > VENDOR1848_VREF_MAX || ranks < 1 || ranks > 2)
        return -1;
    unsigned index[VENDOR1848_VREF_MAX], n = 0;
    for (unsigned j = 0; j < count; j++)
    {
        if (j && (rows[j].value >= rows[j - 1].value || rows[j - 1].value - rows[j].value != 10))
            return -1;
        unsigned valid = 1;
        for (unsigned k = 0; k < 2 * ranks; k++)
            if (!rows[j].sample[k])
                valid = 0;
        if (valid)
            index[n++] = j;
    }
    out->valid = n;
    if (n < 7)
        return -2;
    for (unsigned rank = 0; rank < ranks; rank++)
    {
        uint32_t best = 0;
        for (unsigned i = 3; i < n - 3; i++)
        {
            uint32_t sum = 0;
            for (unsigned j = i - 3; j <= i + 3; j++)
                sum +=
                    (uint32_t)rows[index[j]].sample[rank * 2] + rows[index[j]].sample[rank * 2 + 1];
            if (sum > best)
            {
                best = sum;
                out->selected[rank] = rows[index[i]].value;
            }
        }
        out->score[rank] = best;
    }
    return 0;
}

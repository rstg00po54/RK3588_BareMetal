#include "main528_access.h"
struct span
{
    uint32_t first, last;
    uint16_t rd, wr;
};
static const struct span spans[] = {
#include "main528_access_table.inc"
};
static unsigned slot(enum main528_stage s, unsigned ch)
{
    if (s == MAIN528_TRAIN)
        return ch < 4 ? 4 + ch : 0;
    if (s == MAIN528_LATE)
        return ch < 4 ? 10 + ch : 0;
    if (ch != 4)
        return 0;
    switch (s)
    {
        case MAIN528_CLEAR:
            return 1;
        case MAIN528_PROBE:
            return 2;
        case MAIN528_SECOND:
            return 3;
        case MAIN528_POST50:
            return 8;
        case MAIN528_WALK:
            return 9;
        case MAIN528_FINAL:
            return 14;
        default:
            return 0;
    }
}
int main528_access_enter(struct main528_access *a, enum main528_stage s, unsigned ch)
{
    if (!a || a->rejected)
        return -1;
    unsigned n = slot(s, ch);
    if (!n || n != a->slot + 1)
    {
        a->rejected = 1;
        return -1;
    }
    a->slot = n;
    return 0;
}
int main528_access_allowed(const struct main528_access *a, uintptr_t addr, unsigned write)
{
    if (!a || a->rejected || a->slot < 1 || a->slot > 14 || write > 1 || (addr & 3) ||
        addr > UINT32_MAX)
        return 0;
    /* Additional read-only guard of autonomous power-down after resume. */
    if (a->slot == 14 && !write)
        for (unsigned ch = 0; ch < 4; ch++)
            if (addr == 0xf7010180UL + ch * 0x1000000UL)
                return 1;
    unsigned lo = 0, hi = sizeof spans / sizeof spans[0];
    while (lo < hi)
    {
        unsigned m = lo + (hi - lo) / 2;
        const struct span *s = &spans[m];
        if (addr < s->first)
            hi = m;
        else if (addr > s->last)
            lo = m + 1;
        else
            return !!((write ? s->wr : s->rd) & (1U << (a->slot - 1)));
    }
    return 0;
}
int main528_access_walk(const struct main528_access *a, uint64_t addr)
{
    return a && !a->rejected && a->slot == 9 && !(addr & 3) && addr >> 33 < 4 &&
           (addr & UINT64_C(0x1ffffffff)) < 64;
}

#include "post528_phase_mem.h"
static uint64_t addr(unsigned temporary, unsigned w, unsigned j)
{
    return (temporary ? ((uint64_t)w << 33) : UINT64_C(0x02000000)) + 4 * j;
}
static uint32_t pattern(unsigned w, unsigned j, uint32_t seed)
{
    return 0xa7c39e71U ^ (0x10204081U * j) ^ (0x11112222U * w) ^ seed;
}
int phase528_mem_check(const struct phase528_io *i, unsigned temporary, unsigned fresh,
                       uint32_t seed, struct phase528_result *r)
{
    if (!i || !i->read || !i->write || !r || temporary > 1 || fresh > 1)
        return -1;
    *r = (struct phase528_result){0};
    r->windows = temporary ? 4 : 1;
    unsigned n = temporary ? 16 : 64;
    /* Write all windows first, so aliasing across windows is detectable. */
    if (fresh)
        for (unsigned w = 0; w < r->windows; w++)
            for (unsigned j = 0; j < n; j++)
                if (i->write(i->ctx, addr(temporary, w, j), pattern(w, j, seed)))
                    return -2;
    for (unsigned w = 0; w < r->windows; w++)
        for (unsigned j = 0; j < n; j++)
        {
            uint64_t a = addr(temporary, w, j);
            uint32_t v, e = pattern(w, j, seed);
            struct phase528_bank *b = &r->bank[w];
            if (i->read(i->ctx, a, &v))
                return -3;
            b->count++;
            if (v != e)
            {
                if (!b->bad)
                {
                    b->first = a;
                    b->expected = e;
                    b->actual = v;
                }
                b->bad++;
                if (v == (e << 16))
                    b->left16++;
                if (v == (e >> 16))
                    b->right16++;
            }
        }
    return 0;
}

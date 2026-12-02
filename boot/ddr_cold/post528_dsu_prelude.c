#include "post528_dsu_prelude.h"
static uintptr_t addr(unsigned j)
{
    return 0xfe0100f0UL + 4 * j;
}
static int valid(const struct dsu528_io *i, const struct dsu528_state *s)
{
    return i && i->read && i->write && s && !(s->pending & ~15U);
}
int dsu528_prelude_restore(const struct dsu528_io *i, struct dsu528_state *s)
{
    if (!valid(i, s))
        return -1;
    for (unsigned j = 0; j < 4; j++)
        if (s->pending & (1U << j))
        {
            uint32_t v;
            if (!i->write(i->ctx, addr(j), s->saved[j]) && !i->read(i->ctx, addr(j), &v) &&
                v == s->saved[j])
                s->pending &= ~(1U << j);
        }
    return s->pending ? -3 : 0;
}
int dsu528_prelude_begin(const struct dsu528_io *i, struct dsu528_state *s)
{
    if (!valid(i, s) || s->pending)
        return -1;
    /* Refuse all unexpected states before the first store. */
    for (unsigned j = 0; j < 4; j++)
        if (i->read(i->ctx, addr(j), &s->saved[j]) || s->saved[j] != 0xffffU)
            return -1;
    /* Original writes all four consecutive CON words to zero, in order. */
    for (unsigned j = 0; j < 4; j++)
    {
        s->pending |= 1U << j;
        if (i->write(i->ctx, addr(j), 0))
            goto fail;
    }
    for (unsigned j = 0; j < 4; j++)
    {
        uint32_t v;
        if (i->read(i->ctx, addr(j), &v) || v)
            goto fail;
    }
    return 0;
fail:
    return dsu528_prelude_restore(i, s) ? -3 : -2;
}

#include "probe.h"
static unsigned row(unsigned mr)
{
    return 14 + ((((mr >> 2) & 15) + 1) >> 1);
}
int probe_lp4_checked(const struct probe_io *io, struct probe_state *s, int (*status)(void *))
{
#define CHECK()                                                                                    \
    do                                                                                             \
    {                                                                                              \
        if (status)                                                                                \
        {                                                                                          \
            int err = status(io->ctx);                                                             \
            if (err)                                                                               \
                return err;                                                                        \
        }                                                                                          \
    } while (0)
#define MRR(var, ch, rank, mr)                                                                     \
    do                                                                                             \
    {                                                                                              \
        (var) = io->mrr(io->ctx, ch, rank, mr);                                                    \
        CHECK();                                                                                   \
    } while (0)
    if (!io || !s || !io->read || !io->write || !io->train || !io->mrr || !io->mrw || !io->pulse ||
        (s->type != 7 && s->type != 8) || s->freq > 532 || !s->freq)
        return -2;
    for (unsigned i = 0; i < 4; i++)
        if (s->active[i] != 15 && s->active[i] >= 4)
            return -2;
    for (unsigned i = 0; i < 4; i++)
    {
        unsigned ch = s->active[i];
        if (ch == 15)
            continue;
        uint64_t b = s->b[ch], p = s->phy[ch], c = b + 0x10000;
        uint32_t *g = s->g[ch];
        int rc = io->train(io->ctx, ch, 16);
        if (rc)
        {
            if (!ch)
                return -1;
            for (unsigned j = i; j < 4; j++)
                s->active[j] = 15;
            return rc;
        }
        if (s->attempt <= 1)
        {
            if (!ch)
            {
                unsigned v;
                MRR(v, ch, 1, 14);
                if (v != (s->type == 7 ? 0x4dU : 0x5dU))
                    return -1;
            }
            io->mrw(io->ctx, ch, 3, 14, io->read(io->ctx, b + 0x50c) & 0xffff);
            CHECK();
            rc = io->train(io->ctx, ch, 8);
            if (rc)
            {
                if (ch)
                    for (unsigned j = i; j < 4; j++)
                        s->active[j] = 15;
                return rc;
            }
        }
        /* v1.18 9fe4..9fec: no extra latch at 528 MHz. */
        (void)p;
#ifndef VENDOR1848_PREFIX
        io->write(io->ctx, p + 4, io->read(io->ctx, p + 4) | 0x20);
        io->write(io->ctx, p + 0x10, io->read(io->ctx, p + 0x10) | 0x200);
        io->pulse(io->ctx, ch);
        CHECK();
        io->write(io->ctx, p + 0x10, io->read(io->ctx, p + 0x10) & ~0x200U);
#endif
        g[3] = 1;
        unsigned mr;
        MRR(mr, ch, 1, 8);
        g[2] = 3;
        g[6] = row(mr);
        g[1] = 10;
        g[4] = 1;
        if (((mr >> 6) & 3) == 1)
        {
            g[4] = 0;
            g[6]++;
        }
        g[5] = (mr >> 2) & 1;
        uint32_t saved = io->read(io->ctx, c + 0x180);
        io->write(io->ctx, c + 0x180, 0);
        static const unsigned regs[] = {12, 5, 14};
        unsigned dual = 1;
        for (unsigned k = 0; k < 3; k++)
        {
            unsigned a, d;
            MRR(a, ch, 1, regs[k]);
            MRR(d, ch, 2, regs[k]);
            if ((a ^ d) & 255)
            {
                dual = 0;
                break;
            }
        }
        if (!dual)
        {
            g[7] = 0;
            g[11] = 0;
        }
        else
        {
            MRR(mr, ch, 2, 8);
            g[7] = row(mr);
            unsigned narrow = ((mr >> 6) & 3) == 1;
            if (narrow == g[4])
            {
                unsigned v;
                MRR(v, ch, narrow ? 1 : 2, 0);
                if (!(v & 2))
                    return -1;
            }
            if (narrow)
            {
                g[4] = 0;
                g[7]++;
            }
            g[11] = g[7];
        }
        g[0] = 1 + dual;
        io->write(io->ctx, c + 0x180, saved);
        g[10] = g[6];
    }
    return 0;
}

#undef CHECK
#undef MRR
int probe_lp4(const struct probe_io *io, struct probe_state *s)
{
    return probe_lp4_checked(io, s, 0);
}

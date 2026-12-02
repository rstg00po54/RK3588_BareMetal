#include "high_train.h"
#define RD(o) io->read(io->ctx, (o))
#define WR(o, v) io->write(io->ctx, (o), (v))
int high_train_1e48(const high_io *io, uint32_t freq, uint32_t rank, uint32_t phase,
                    uint32_t max_poll)
{
    if (freq <= 799)
        return 0;
    uint32_t mode = RD(0xb8) >> 30;
    uint32_t flag = mode ? ((RD(0xbc + 4 * (mode - 1)) >> 10) & 1) : ((RD(4) >> 28) & 1);
    if (!flag)
    {
        if (rank == 1)
            return 0;
        if (rank == 3)
            rank = 0;
    }
    if (phase != 1)
    {
        WR(0xac, 0x55aa);
        WR(0xa7c, 0xaa550000);
        uint32_t v = RD(0xa24);
        WR(0xa24, v | 0x20);
        v = RD(0xa24) & 0xffffcfffU;
        WR(0xa24, v | ((flag && rank == 3) ? 0x3000U : 0x1000U << (rank & 31)));
        v = RD(0xa24);
        WR(0xa24, v | 1);
        if (!phase)
            return 0;
    }
    uint32_t v;
    do
    {
        if (!max_poll--)
            return -2;
        v = RD(0xa24);
    } while (!(v & 2));
    v = RD(0xa24);
    WR(0xa24, v & ~1U);
    v = RD(0xa24);
    WR(0xa24, v & ~0x3000U);
    v = RD(0xa24);
    WR(0xa24, v & ~0x20U);
    if (RD(0xe8) & 0xffff)
        return -1;
    return (RD(0xec) & 3) ? -1 : 0;
}

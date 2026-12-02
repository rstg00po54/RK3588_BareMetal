#include "training_mode8.h"
#define RD(o) io->read(io->ctx, (o))
#define WR(o, v) io->write(io->ctx, (o), (v))
#define RM(o, m, v) WR(o, (RD(o) & (uint32_t)(m)) | (uint32_t)(v))
static void pulse(const struct training_io *io, void (*delay)(void *, uint32_t))
{
    RM(0x50, ~0u, 0x01000000u);
    delay(io->ctx, 1);
    RM(0x50, ~0x01000000u, 0);
}
int training_mode8_after_dispatch(const struct training_io *io, void (*delay)(void *, uint32_t),
                                  unsigned rank, unsigned polls)
{
    if (!io || !io->read || !io->write || !delay || !polls || (rank != 0 && rank != 1 && rank != 3))
        return -1;
    RM(4, ~0u, 0x04000000);
    RM(0x14, ~0x3fu, 0);
    RM(0x160, ~2u, 0);
    WR(0x98, 0x00ff55aa);
    WR(0x9c, 0xff00aa55);
    WR(0xa0, 0x00ff55aa);
    WR(0xa4, 0xff00aa55);
    WR(0xa8, 0x5aa5);
    RM(0xa24, ~0u, 0x40);
    RM(0xa24, ~0xc000u, rank == 3 ? 0xc000u : 0x4000u << rank);
    RM(0xa24, ~0u, 1);
    while (!(RD(0xa24) & 2))
    {
        if (--polls == 0)
            return -3;
    }
    RM(0xa24, ~1u, 0);
    RM(0xa24, ~0xc000u, 0);
    RM(0xa24, ~0x40u, 0);
    if (RD(0xb8) >> 30)
        return -2; /* 4e24 post-trigger mode check */
    uint32_t b0 = RD(0xb0), b4 = RD(0xb4), p = training_period(b0, b4), raw[10];
    for (unsigned i = 0; i < 10; i++)
        raw[i] = RD(i == 9 ? 0x254 : 0x1f0 + 12 * i);
    if (training_validate(raw, p))
        return -4; /* fail closed; reset required */
    RM(4, ~0u, 0x20);
    RM(0x10, ~0u, 0x200);
    training_pack_raw(io, raw, p);
    pulse(io, delay);
    RM(0x10, ~0x200u, 0);
    RM(0x14, ~0x3fu, 0x2f);
    RM(4, ~0x04000000u, 0);
    for (unsigned i = 0; i < 10; i++)
    {
        WR(0x8b0 + 4 * i, 0);
        WR(0x910 + 4 * i, 0);
        WR(0x880 + 4 * i, 0);
        WR(0x8e0 + 4 * i, 0);
    }
    WR(0xdd0, 0);
    WR(0xdd4, 0);
    WR(0xdd8, 0);
    WR(0xddc, 0);
    pulse(io, delay);
    if ((RD(0xe8) & 0xffff) || (RD(0xec) & 3))
        return -5;
    return 0; /* original outer cleanup not included */
}

int training_mode8_inner(const struct training_io *io, void (*delay)(void *, uint32_t),
                         unsigned rank, unsigned polls)
{
    if (!io || !io->read || !io->write || !delay || !polls || (rank != 0 && rank != 1 && rank != 3))
        return -1;
    if (io->read(io->ctx, 0xb8) >> 30)
        return -2;
    return training_mode8_after_dispatch(io, delay, rank, polls);
}

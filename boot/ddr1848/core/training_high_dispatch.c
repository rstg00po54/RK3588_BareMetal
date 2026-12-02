#include "training_high_dispatch.h"
#include "training_math.h"
#include "high_train.h"
#define CT 0u
#define PH 1u
#define RD(s, o) io->read(io->ctx, (s), (o))
#define WR(s, o, v) io->write(io->ctx, (s), (o), (v))
#define RM(s, o, k, v) WR(s, o, (RD(s, o) & (uint32_t)(k)) | (uint32_t)(v))
#define C(o) (0x10000u + (o))
static uint32_t rdphy(void *x, uint32_t o)
{
    const struct cold_io *io = x;
    return RD(PH, o);
}
static void wrphy(void *x, uint32_t o, uint32_t v)
{
    const struct cold_io *io = x;
    WR(PH, o, v);
}
static int train_phase(const struct cold_io *io, unsigned freq, unsigned rank, unsigned phase,
                       unsigned polls)
{
    high_io p = {rdphy, wrphy, (void *)io};
    return high_train_1e48(&p, freq, rank, phase, polls);
}
static int train(const struct cold_io *io, unsigned freq, unsigned rank, unsigned polls)
{
    return train_phase(io, freq, rank, 255, polls);
}
static unsigned prepare(const struct cold_io *io, unsigned freq)
{
    unsigned changed = !(RD(CT, C(0x280)) & 0x80000000u);
    if (changed)
        RM(CT, C(0x280), ~0u, 0x80000000u);
    RM(CT, C(0x208), ~0u, 1);
    WR(CT, C(0x208), RD(CT, C(0x208)) ^ 16u);
    RM(PH, 4, ~0x400000u, 0);
    RM(PH, 0x50, ~0x10000000u, 0);
    RM(PH, 0xb0, ~0u, 0x800000u);
    RM(PH, 8, 0xf80fffffu, freq <= 1199 ? 0x800000u : freq <= 1599 ? 0x400000u : 0x100000u);
    return changed;
}
static void finish(const struct cold_io *io, unsigned changed)
{
    RM(PH, 0xb0, ~0x800000u, 0);
    RM(PH, 0x160, ~1u, 0);
    RM(PH, 4, ~0u, 0x400000u);
    RM(PH, 0x50, ~0u, 0x1000000u);
    io->delay(io->ctx, 1);
    RM(PH, 0x50, ~0x1000000u, 0);
    if (changed)
        RM(CT, C(0x280), 0x7fffffffu, 0);
    RM(CT, C(0x208), ~1u, 0);
    WR(CT, C(0x208), RD(CT, C(0x208)) ^ 16u);
}
static int scan(const struct cold_io *io, unsigned freq, unsigned rank, unsigned mode,
                unsigned bank, unsigned polls, unsigned scan_requested, uint32_t stored,
                unsigned phase)
{
    if (!scan_requested || (rank != 0 && rank != 3) || phase == 1)
        return train_phase(io, freq, rank, phase, polls);
    uint32_t base = mode ? ((RD(PH, 0xbc + 4 * (mode - 1)) >> 14) & 63u) : (RD(PH, 0) & 63u),
             off = 0xa2c + 16 * mode, mask = 0;
    int d;
    if (stored)
    {
        uint32_t candidate = ((4250000u / freq + stored) * freq) / 1000000u;
        if (candidate == 255 || !candidate)
            return -1;
        d = (int)(candidate > 18 ? 18 : candidate);
        if ((base + (uint32_t)d) & 1)
            d--;
    }
    else
    {
        for (unsigned d = (base & 1) ? 1 : 2; d <= 18; d += 2)
        {
            RM(PH, off, 0xfffff83fu, d << 6);
            int r = train(io, freq, 0, polls);
            if (r == -2)
                return -2;
            if (!r)
                mask |= 1u << d;
        }
        d = training_select(base, mask);
        if (d < 0)
            return -1;
    }
    RM(PH, off, 0xfffff83fu, (uint32_t)d << 6);
    RM(PH, 0x688, 0xfffffe1fu, 0x100);
    WR(CT, C(0xc80), 0);
    RM(CT, 0x580 + (bank << 20), 0xffc0ffffu, (base - 3u + (uint32_t)d) << 16);
    WR(CT, C(0xc80), 1);
    while (!(RD(CT, C(0xc84)) & 1u))
    {
        if (!--polls)
            return -2;
    }
    return train_phase(io, freq, rank, phase, polls);
}
static int mode8(const struct cold_io *io, unsigned rank, unsigned polls, unsigned phase)
{
    unsigned mode = RD(PH, 0xb8) >> 30,
             flag = mode ? ((RD(PH, 0xbc + 4 * (mode - 1)) >> 11) & 1u) : ((RD(PH, 4) >> 29) & 1u);
    if (!flag)
    {
        if (rank == 1)
            return 0;
        if (rank == 3)
            rank = 0;
    }
    if (phase != 1)
    {
        RM(PH, 4, ~0u, 0x20000);
        RM(PH, 0x160, 0xfffffc00u, 0x7e);
        RM(PH, 0x14, 0xfffff03fu, 0xa80);
        const uint32_t patterns[] = {0xaa55aa55, 0xaa55aa55, 0xaa55aa55, 0xaa55aa55, 0xaa55aa55,
                                     0xaaaa5555, 0xaaaa5555, 0x5555aaaa, 0xaa55aa55, 0x55aa55aa,
                                     0x55aa55aa, 0xaa55aa55, 0x5555,     0xaaaa,     0x5aa5};
        for (unsigned i = 0; i < 15; i++)
            WR(PH, 0x93c + 4 * i, patterns[i]);
        WR(PH, 0x98, 0x00ff55aa);
        WR(PH, 0x9c, 0xff00aa55);
        WR(PH, 0xa0, 0x00ff55aa);
        WR(PH, 0xa4, 0xff00aa55);
        WR(PH, 0xa8, 0x5aa5);
        RM(PH, 0xa24, ~0u, 0x40);
        RM(PH, 0xa24, ~0xc000u, rank == 3 ? 0xc000u : 0x4000u << rank);
        RM(PH, 0xa24, ~0u, 1);
        if (phase == 0)
            return 0;
    }
    while (!(RD(PH, 0xa24) & 2u))
    {
        if (!--polls)
            return -2;
    }
    RM(PH, 0xa24, ~1u, 0);
    RM(PH, 0xa24, ~0xc000u, 0);
    RM(PH, 0xa24, ~0x40u, 0);
    if (RD(PH, 0xe8) & 0xffff)
        return -1;
    return (RD(PH, 0xec) & 3) ? -1 : 0;
}
int training_high_dispatch_ex(const struct cold_io *io, unsigned freq, unsigned rank, unsigned mode,
                              unsigned bank, unsigned op, unsigned polls, unsigned scan_requested,
                              uint32_t stored)
{
    if (!io || !io->read || !io->write || !io->delay || !polls || freq <= 1065 ||
        (rank != 0 && rank != 1 && rank != 3) || mode > 3 || bank > 3 ||
        (op != 8 && op != 16 && op != 24))
        return -3;
    unsigned changed = prepare(io, freq);
    int r = 0;
    if (op & 16)
        r = scan(io, freq, rank, mode, bank, polls, scan_requested, stored, 255);
    if (!r && (op & 8))
        r = mode8(io, rank, polls, 255);
    if (r)
        return r;
    finish(io, changed);
    return 0;
}

int training_high_dispatch(const struct cold_io *io, unsigned freq, unsigned rank, unsigned mode,
                           unsigned bank, unsigned op, unsigned polls)
{
    return training_high_dispatch_ex(io, freq, rank, mode, bank, op, polls, 1, 0);
}

/* Explicit per-channel persistent guard, replacing vendor stack scratch.
 * Valid only for the four high-frequency DFS calls. Do not call out of order.
 * Negative result leaves partially configured hardware; cold restart required. */
int training_high_async(const struct cold_io *io, unsigned freq, unsigned rank, unsigned mode,
                        unsigned bank, unsigned op, unsigned arg8, unsigned polls,
                        unsigned scan_requested, uint32_t stored,
                        struct training_async_state *state)
{
    if (!io || !io->read || !io->write || !io->delay || !state || !polls || freq <= 1065 ||
        (rank != 0 && rank != 1 && rank != 3) || mode > 3 || bank > 3)
        return -3;
    unsigned phase = arg8 & 255u;
    if (op == 16 && arg8 == 0x100 && state->stage == 0)
    {
        state->changed = prepare(io, freq);
        state->stage = 1;
    }
    else if (op == 16 && arg8 == 1 && state->stage == 1)
        state->stage = 2;
    else if (op == 8 && arg8 == 0 && state->stage == 2)
        state->stage = 3;
    else if (op == 8 && arg8 == 0x201 && state->stage == 3)
        state->stage = 4;
    else
        return -3;
    int r = op == 16 ? scan(io, freq, rank, mode, bank, polls, scan_requested, stored, phase)
                     : mode8(io, rank, polls, phase);
    if (r)
    {
        state->stage = 5;
        return r;
    }
    if (arg8 & 0x200)
    {
        finish(io, state->changed);
        state->stage = 0;
    }
    return 0;
}

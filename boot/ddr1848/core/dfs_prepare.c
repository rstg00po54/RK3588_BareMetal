#include "dfs_prepare.h"
#define R(a) io->read(io->ctx, (a))
#define W(a, v) io->write(io->ctx, (a), (v))
#define Q(a) io->read64(io->ctx, (a))
#define CALL(fn, a, b, c, d, e, f)                                                                 \
    do                                                                                             \
    {                                                                                              \
        const uint64_t args[6] = {(a), (b), (c), (d), (e), (f)};                                   \
        if (io->helper(io->ctx, (fn), args, &ret) < 0)                                             \
            return -3;                                                                             \
    } while (0)
static int valid(const dfs_prepare_io *io, const dfs_prepare_mem *m)
{
    return io && m && io->read && io->write && io->read64 && io->helper && m->h && m->active_r &&
           m->work_r && m->p && m->t && m->active_r != m->work_r;
}
int dfs_prepare_global(const dfs_prepare_io *io, const dfs_prepare_mem *m, uint32_t freq,
                       uint32_t bank, dfs_prepare_plan *out)
{
    if (!valid(io, m) || !out || bank > 3 || !freq)
        return -2;
    uint64_t h = m->h, r = m->work_r, ret = 0;
    uint32_t type = R(m->active_r + 0x1b4);
    if (type != 7 && type != 8)
        return -2;
    uint64_t k = Q(h + 0x10), phy = Q(h + 8);
    unsigned pll = (R(k + 0x300) & 1) ^ 1, old = R(phy + 0xb8) >> 30, sel = 0;
    if (bank)
    {
        if (old == 3)
            return -4;
        sel = old == 1 ? 2 : 1;
    }
    CALL(0xa0c, r, 0, 0x358, 0, 0, 0);
    CALL(0x6dc4, r, m->p, m->t, freq, type, 0);
    CALL(0xa28, r + 0x2e8, m->active_r + 0x2e8, 0x40, 0, 0, 0);
    CALL(0xa28, r + 0x328, m->active_r + 0x328, 0x20, 0, 0, 0);
    unsigned f = R(Q(r + 0x228) + 0x2c);
    unsigned t = R(r + 0x1b4);
    CALL(0x3228, t, f, 0, 0, 0, 0);
    *out = (dfs_prepare_plan){freq, type, bank, sel, pll, ret};
    return 0;
}
int dfs_prepare_channel(const dfs_prepare_io *io, const dfs_prepare_mem *m,
                        const dfs_prepare_plan *p, unsigned slot, dfs_transition_cfg *out,
                        uint32_t *saved_phy)
{
    if (!valid(io, m) || !p || !out || !saved_phy || slot > 3 || p->bank > 3 || p->selector > 2 ||
        p->pllbank > 1 || (p->type != 7 && p->type != 8) || !p->row)
        return -2;
    uint64_t h = m->h, r = m->work_r, ret = 0;
    unsigned ch = R(h + 0xd8 + 4 * slot);
    if (ch == 15)
        return 1;
    if (ch > 3)
        return -2;
    uint64_t base = h + 32 * ch, b = Q(base), phy = Q(base + 8), f = (uint64_t)p->bank << 20;
    W(phy + 4, R(phy + 4) & ~8u);
    CALL(0x1b64, 1, ch, 1, 3, 0, 0);
    CALL(0x1b64, 2, ch, 1, 3, 0, 0);
    W(phy + 0xb8, R(phy + 0xb8) & ~0x2000u);
    CALL(0x17bc, h, ch, p->pllbank, 2u * R(r + 0x1b0), 0, 0);
    uint64_t g = slot * 0x6c;
    W(r + g, R(m->active_r + g));
    W(r + g + 12, R(m->active_r + g + 12));
    unsigned type = R(r + 0x1b4);
    if (type != 7 && type != 8)
        return -2;
    W(b + 0x10c80, 0);
    CALL(0x53e4, h, ch, r, p->bank, 0, 0);
    unsigned e = R(h + 0xe8), l = R(h + 0xec) & 31;
    W(b + f + 0xd0c,
      (R(b + f + 0xd0c) & 0xff00ffe0u) | ((p->bank == 1 && !e ? 0x60 : e & 255) << 16) | l);
    CALL(0x2730, b, 0, 0, 0, 0, 0);
    CALL(0x6180, h, ch, r, p->selector, 0, 0);
    CALL(0x6214, h, ch, r, p->selector, p->bank, 1);
    unsigned mr = R(b + f + 0x504) & 0xff3fu;
    CALL(0x2290, b, 3, 13, mr | (0x80u >> p->pllbank), 0, 0);
    W(phy + 0xa84, (R(phy + 0xa84) & ~255u) | (p->pllbank * 0xc0u) | mr);
    CALL(0x32a0, h, ch, r, p->bank, p->selector, 1);
    CALL(0x6b34, b, p->bank, type, 0, 0, 0);
    CALL(0xc6ec, h, ch, r, 0, 0, 0);
    CALL(0x2748, b, p->bank, m->active_r + ch * 0x6c, p->type, p->freq, 0);
    CALL(0xccb4, h, ch, r, 0, 0, 0);
    uint64_t grf = Q(h + (ch < 2 ? 0xc8 : 0xd0)), k = Q(base + 16);
    *saved_phy = R(phy + (p->selector == 1 ? 0xaf4 : p->selector == 2 ? 0xaf8 : 0xadc));
    /* Row is in original image SRAM. Aligned read and byte extraction. */
    unsigned row1 = (R(p->row & ~3ull) >> (((p->row + 1) & 3) * 8)) & 255u;
    if ((p->row & 3) == 3)
        row1 = R(p->row + 1) & 255u;
    if (row1 > 1)
        return -2;
    *out = (dfs_transition_cfg){b, phy, k, grf, ch, p->bank, p->selector, p->pllbank, row1};
    return 0;
}
int dfs_switch_pretraining(const dfs_prepare_io *io, const dfs_prepare_mem *m,
                           void (*delay)(void *, uint32_t), uint32_t freq, uint32_t bank,
                           unsigned polls, dfs_prepare_plan *plan, dfs_pretrain_result *res)
{
    if (!valid(io, m) || !delay || !polls || !plan || !res)
        return -2;
    *res = (dfs_pretrain_result){0, 15, 0};
    unsigned used = 0;
    for (unsigned i = 0; i < 4; i++)
    {
        unsigned ch = R(m->h + 0xd8 + 4 * i);
        if (ch == 15)
            continue;
        if (ch > 3 || (used & (1u << ch)))
        {
            res->error = -2;
            return -2;
        }
        used |= 1u << ch;
    }
    if (!used)
    {
        res->error = -2;
        return -2;
    }
    int rc = dfs_prepare_global(io, m, freq, bank, plan);
    if (rc)
    {
        res->error = rc;
        return rc;
    }
    const dfs_transition_io tr = {io->ctx, io->read, io->write, delay, 0};
    for (unsigned i = 0; i < 4; i++)
    {
        dfs_transition_cfg q;
        uint32_t saved;
        rc = dfs_prepare_channel(io, m, plan, i, &q, &saved);
        if (rc == 1)
            continue;
        if (rc)
        {
            *res = (dfs_pretrain_result){1, i, rc};
            return rc;
        }
        rc = dfs_transition_direct(&tr, &q, polls);
        if (rc)
        {
            *res = (dfs_pretrain_result){2, i, rc};
            return rc;
        }
    }
    *res = (dfs_pretrain_result){3, 15, 0};
    return 0;
}

#include "dfs_transition.h"
#define R(a) io->read(io->ctx, (a))
#define W(a, v) io->write(io->ctx, (a), (v))
#define SET(a, m) W(a, R(a) | (m))
#define CLR(a, m) W(a, R(a) & ~(uint32_t)(m))
#define CALL(fn, a, b, c, d)                                                                       \
    do                                                                                             \
    {                                                                                              \
        const uint64_t args[4] = {(a), (b), (c), (d)};                                             \
        if (io->helper(io->ctx, (fn), args, &ret) < 0)                                             \
            return -3;                                                                             \
    } while (0)
#define COMMIT() CALL(0x2730, B, 0, 0, 0)
#define WAIT(a, m, v)                                                                              \
    do                                                                                             \
    {                                                                                              \
        unsigned n = polls;                                                                        \
        while ((R(a) & (m)) != (v))                                                                \
        {                                                                                          \
            if (--n == 0)                                                                          \
                return -1;                                                                         \
        }                                                                                          \
    } while (0)
int dfs_transition_lp4(const dfs_transition_io *io, const dfs_transition_cfg *q, unsigned polls)
{
    if (!io || !q || !io->read || !io->write || !io->delay || !io->helper || !polls || q->ch > 3 ||
        q->bank > 3 || q->selector > 2 || q->pllbank > 1 || q->row_byte1 > 1)
        return -2;
    uint64_t B = q->ctl, C = B + 0x10000, A = B + 0x20000, P = q->phy,
             G = q->grf + 4 * (0x4c + (q->ch & 1)), F = (uint64_t)q->bank << 20, K = q->phycru;
    uint32_t ret = 0, gate, pwr = 0, keep508, keep518, keepa80, keep184, keep500, keep15, mr;
    CLR(A + 0x90, 1);
    WAIT(A + 0x114, 0x10001, 0);
    CALL(0xcb2c, B, 0, 0, 0);
    gate = ret;
    SET(C + 0xb84, 2);
    WAIT(C + 0xb88, 0x36000000, 0x36000000);
    if (R(C + 0x100) & 1)
    {
        if (R(C + 0x200) & 0x100)
        {
            CLR(C + 0x100, 1);
            pwr = 1;
        }
        else
        {
            SET(C + 0x100, 4);
            pwr = 2;
        }
    }
    W(C + 0xc80, 0);
    keep508 = R(C + 0x508) >> 31;
    if (!keep508)
        SET(C + 0x508, 0x80000000u);
    COMMIT();
    SET(C + 0xb8c, 0x20000);
    WAIT(C + 0xb90, 0x20000, 0);
    W(C + 0xc80, 0);
    keep518 = R(C + 0x518) & 1;
    if (keep518)
        CLR(C + 0x518, 1);
    COMMIT();
    keepa80 = R(B + F + 0xa80) & 1;
    if (keepa80)
        CLR(B + F + 0xa80, 1);
    W(C + 0xc80, 0);
    keep184 = R(C + 0x184);
    CLR(C + 0x184, 1);
    COMMIT();
    WAIT(C + 0x14, 7, 1);
    keep500 = R(C + 0x500);
    W(C + 0x500, 0);
    WAIT(C + 0x514, 6, 0);
    CLR(C + 0x180, 0x200);
    SET(C + 0x180, 0x800);
    WAIT(C + 0x14, 7, 3);
    WAIT(C + 0x14, 0x30, 0x20);
    SET(C + 0xb84, 1);
    WAIT(C + 0xb88, 0x30000000, 0x30000000);
    W(C + 0xc80, 0);
    CLR(C + 0x510, 1);
    COMMIT();
    keep15 = (R(C + 0x508) >> 15) & 1;
    if (keep15)
    {
        W(C + 0xc80, 0);
        CLR(C + 0x508, 0x8000);
        COMMIT();
    }
    W(P + 0xb8, (R(P + 0xb8) & 0x3fffffffu) | (q->selector << 30));
    CLR(P + 0xe04, 0x80000000u);
    W(C + 0xc80, 0);
    SET(C + 0x510, 0x20);
    COMMIT();
    WAIT(C + 0x514, 1, 0);
    W(G, 0x80000);
    W(K + 0xa00, 0x20002);
    W(G, 0x30000 | q->selector);
    W(K + 0x300, 0x10000 | q->pllbank);
    W(K + 0xa00, 0x20000);
    W(G, 0x80008);
    W(C + 0xc80, 0);
    W(C + 8, (R(C + 8) & ~3u) | q->bank);
    COMMIT();
    SET(C + 0x208, 0x10);
    CLR(C + 0x208, 0x10);
    W(C + 0xc80, 0);
    CLR(C + 0x510, 0x20);
    COMMIT();
    if (keep15)
    {
        W(C + 0xc80, 0);
        SET(C + 0x508, 0x8000);
        COMMIT();
    }
    WAIT(C + 0x514, 1, 1);
    SET(P + 0xe04, 0x80000000u);
    W(C + 0xc80, 0);
    SET(C + 0x510, 1);
    COMMIT();
    CLR(C + 0x180, 0x800);
    {
        unsigned n = polls;
        while ((R(C + 0x14) & 7) == 3)
        {
            if (--n == 0)
                return -1;
        }
    }
    W(C + 0x500, keep500);
    CLR(C + 0xb84, 1);
    mr = (R(B + F + 0x504) & 0xff7f) | (q->pllbank << 7) | (q->pllbank << 6);
    CALL(0x2290, B, 3, 13, mr | 8);
    io->delay(io->ctx, 1);
    CALL(0x2290, B, 3, 13, mr);
    CLR(C + 0xb84, 2);
    if (pwr == 1)
    {
        SET(C + 0x100, 1);
        SET(C + 0x100, 4);
    }
    if (pwr)
        CLR(C + 0x100, 4);
    if (!keep508)
    {
        W(C + 0xc80, 0);
        CLR(C + 0x508, 0x80000000u);
        COMMIT();
    }
    W(C + 0xc80, 0);
    if (keep518)
        SET(C + 0x518, 1);
    COMMIT();
    if (keepa80)
        SET(B + F + 0xa80, 1);
    W(C + 0xc80, 0);
    W(C + 0x184, keep184);
    COMMIT();
    CALL(0xcb5c, B, gate, 0, 0);
    SET(A + 0x90, 1);
    W(G, 0x200020);
    W(G, 0x100010);
    W(P + 0xb0, (R(P + 0xb0) & ~0x20u) | (q->row_byte1 << 5));
    CLR(P + 0xb0, 0x40);
    SET(P + 0xb0, 0x40);
    WAIT(P + 0xb4, 0x40000, 0x40000);
    W(G, 0x100000);
    W(G, 0x200000);
    return 0;
}
/* Direct helper backend, kept separate so the outer hook trace remains testable. */
struct direct_ctx
{
    const dfs_transition_io *parent;
    unsigned polls;
};
static uint32_t direct_r(void *v, uint64_t a)
{
    struct direct_ctx *d = v;
    return d->parent->read(d->parent->ctx, a);
}
static void direct_w(void *v, uint64_t a, uint32_t x)
{
    struct direct_ctx *d = v;
    d->parent->write(d->parent->ctx, a, x);
}
static void direct_d(void *v, uint32_t x)
{
    struct direct_ctx *d = v;
    d->parent->delay(d->parent->ctx, x);
}
static int direct_wait(void *v, uint64_t a, uint32_t mask, uint32_t want)
{
    struct direct_ctx *d = v;
    unsigned n = d->polls;
    while (n--)
        if ((direct_r(v, a) & mask) == want)
            return 0;
    return -1;
}
static int direct_h(void *v, uint32_t fn, const uint64_t a[4], uint32_t *out)
{
    uint64_t b = a[0], c = b + 0x10000, d = b + 0x20000;
    *out = 0;
    switch (fn)
    {
        case 0xcb2c:
            if (direct_r(v, d + 0xe0) & 1)
            {
                direct_w(v, d + 0xe0, direct_r(v, d + 0xe0) & ~1u);
                if (direct_wait(v, d + 0xe4, 1, 0))
                    return -1;
                *out = 1;
            }
            return 0;
        case 0xcb5c:
            if (a[1] == 1)
                direct_w(v, d + 0xe0, direct_r(v, d + 0xe0) | 1);
            return 0;
        case 0x2730:
            direct_w(v, c + 0xc80, 1);
            return direct_wait(v, c + 0xc84, 1, 1);
        case 0x2290:
            if (direct_wait(v, c + 0x90, 1, 0))
                return -1;
            direct_w(v, c + 0x80, (uint32_t)a[1] << 4);
            direct_w(v, c + 0x84, ((uint32_t)a[2] << 8) | ((uint32_t)a[3] & 255));
            direct_w(v, c + 0x80, direct_r(v, c + 0x80) | 0x80000000u);
            if (direct_wait(v, c + 0x80, 0x80000000u, 0))
                return -1;
            return direct_wait(v, c + 0x90, 1, 0);
        default:
            return -1;
    }
}
int dfs_transition_direct(const dfs_transition_io *io, const dfs_transition_cfg *q, unsigned polls)
{
    if (!io || !io->read || !io->write || !io->delay || !polls)
        return -2;
    struct direct_ctx d = {io, polls};
    dfs_transition_io a = {&d, direct_r, direct_w, direct_d, direct_h};
    return dfs_transition_lp4(&a, q, polls);
}

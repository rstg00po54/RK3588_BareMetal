#include "vendor1848_group.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct mock
{
    uint32_t phy[1024];
    unsigned n, w, pulses, candidates, fail, mode;
};
static uint32_t rd(void *x, unsigned sp, uint32_t o)
{
    struct mock *m = x;
    assert(sp == 1 && o < 4096 && !(o & 3));
    m->n++;
    if ((o >= 0x190 && o <= 0x1e4 && (o - 0x190) % 12 == 0) ||
        (o >= 0x614 && o <= 0x668 && (o - 0x614) % 12 == 0))
    {
        unsigned coarse = (m->phy[0xb48 / 4] >> 15) & 7, fine = (m->phy[0xb48 / 4] >> 11) & 7;
        if (o >= 0x614)
            return 100u | (100u << 16);
        if (m->mode == 1)
            return 100u | (100u << 16);
        if (m->mode == 2)
            return 99u | (100u << 16);
        return (100u + (coarse == 5 && fine == 0 ? 30 : 10)) |
               ((100u + (fine == 3 && coarse == 0 ? 40 : 12)) << 16);
    }
    return m->phy[o / 4];
}
static void wr(void *x, unsigned sp, uint32_t o, uint32_t v)
{
    struct mock *m = x;
    assert(sp == 1 && o < 4096 && !(o & 3));
    m->n++;
    m->w++;
    m->phy[o / 4] = v;
}
static void delay(void *x, uint32_t us)
{
    struct mock *m = x;
    assert(us == 1);
    m->pulses++;
}
/* Hook exactly 41b8, allowing independent verification of the outer slice.
 * The actual recovered dispatcher is tested separately by V36. */
int training_high_dispatch_ex(const struct cold_io *io, unsigned f, unsigned rank, unsigned mode,
                              unsigned bank, unsigned op, unsigned polls, unsigned scan,
                              uint32_t stored)
{
    struct mock *m = io->ctx;
    assert(f == 1848 && rank == 0 && mode == 0 && bank == 0 && op == 16 && polls == 8 && !scan &&
           !stored);
    unsigned j = m->candidates++, coarse = (m->phy[0xb48 / 4] >> 15) & 7,
             fine = (m->phy[0xb48 / 4] >> 11) & 7;
    assert(coarse == (j < 8 ? j : 0) && fine == (j < 8 ? 0 : j - 7));
    assert(m->phy[0xb48 / 4] == m->phy[0xb4c / 4]);
    return m->fail == j + 1 ? -2 : 0;
}
int main(void)
{
    for (unsigned mode = 0; mode < 5; mode++)
    {
        struct mock m = {.mode = mode, .fail = mode == 3 ? 6 : 0};
        m.phy[0xb8 / 4] = mode == 4 ? 528 : 1848;
        for (unsigned o = 0xb00; o <= 0xb4c; o += 4)
            m.phy[o / 4] = 0xa5a5ffffu;
        struct cold_io io = {&m, rd, wr, delay};
        struct vendor1848_group_result r;
        int rc = vendor1848_group_scan(&io, 8, &r);
        if (mode == 4)
        {
            assert(rc == -1 && !r.stage && !m.w);
            continue;
        }
        for (unsigned o = 0xb00; o < 0xb48; o += 4)
            assert(m.phy[o / 4] == ((0xa5a5ffffu & 0xfffc45ffu) | 0x200u));
        if (mode == 3)
        {
            assert(rc == -2 && r.stage == 2 && r.candidates == 5 && m.candidates == 6 &&
                   m.pulses == 6 && m.w == 42);
            continue;
        }
        assert(!rc && r.stage == 4 && r.candidates == 15 && m.pulses == 16 && m.w == 82);
        if (mode == 0)
        {
            assert(r.score[0] == 241 && r.score[1] == 320 && r.coarse[0] == 5 && r.fine[0] == 0 &&
                   r.fine[1] == 3 && r.coarse[1] == 0);
        }
        if (mode == 1)
        {
            assert(r.score[0] == 1 && r.score[1] == 0 && !r.fine[0] && !r.coarse[0] && !r.fine[1] &&
                   !r.coarse[1]);
        }
        if (mode == 2)
        {
            assert(r.score[0] == 65529 && r.score[1] == 0 && !r.fine[0] && !r.coarse[0]);
        }
        for (unsigned g = 0; g < 2; g++)
            assert(m.phy[(0xb48 + 4 * g) / 4] ==
                   ((0xa5a5ffffu & 0xfffc47ffu) | 0x200u | ((uint32_t)r.fine[g] << 11) |
                    ((uint32_t)r.coarse[g] << 15)));
        printf("mode=%u candidates=%u writes=%u reads=%u scores=%u/%u\n", mode, r.candidates, m.w,
               m.n - m.w, r.score[0], r.score[1]);
    }
    puts("PASS group scan selection, ties, 16-bit wrap, timeout, wrong frequency");
}

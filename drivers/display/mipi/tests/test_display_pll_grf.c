#include <assert.h>
#include "display_pll_grf.h"
struct fake
{
    uint32_t mode, con[4][7], grf;
    uintptr_t last;
    unsigned writes;
    int reject;
};
static int rd(void *p, uintptr_t a, uint32_t *v)
{
    struct fake *f = p;
    if (a == 0xfd7c0280u)
    {
        *v = f->mode;
        return 0;
    }
    const uintptr_t bases[] = {0xfd7c01c0u, 0xfd7c01a0u, 0xfd7c0160u, 0xfd7c0180u};
    for (unsigned i = 0; i < 4; i++)
        if (a >= bases[i] && a <= bases[i] + 24)
        {
            *v = f->con[i][(a - bases[i]) / 4];
            return 0;
        }
    if (a == f->last)
    {
        *v = f->grf;
        return 0;
    }
    return -1;
}
static int wr(void *p, uintptr_t a, uint32_t v)
{
    struct fake *f = p;
    f->last = a;
    f->writes++;
    if (!f->reject)
        f->grf = (f->grf & ~(v >> 16)) | (v & (v >> 16));
    return 0;
}
int main(void)
{
    struct fake f = {.mode = (1u << 2) | (1u << 8) | (1u << 4) | (1u << 6)};
    struct display_cru_io io = {&f, rd, wr, 1};
    struct display_pll_rates r;
    f.con[0][0] = 200;
    f.con[0][1] = 2 | (1u << 6);
    f.con[0][6] = 1u << 15;
    f.con[1][0] = 500;
    f.con[1][1] = 3 | (2u << 6);
    f.con[1][6] = 1u << 15;
    f.con[2][0] = 198;
    f.con[2][1] = 2 | (2u << 6);
    f.con[2][6] = 1u << 15;
    f.con[3][0] = 131;
    f.con[3][1] = 1 | (2u << 6);
    f.con[3][2] = 0x8000;
    f.con[3][6] = 1u << 15;
    assert(display_pll_read(&io, &r) == 0 && r.gpll == 1200000000 && r.cpll == 1000000000);
    assert(r.v0pll == 594000000 && r.aupll == 783000000 && !r.spll && !f.writes);
    f.con[0][6] = 0;
    f.con[1][1] |= 1u << 13;
    assert(display_pll_read(&io, &r) == 0 && !r.gpll && !r.cpll);
    f.grf = 0xffff;
    assert(display_grf_dphy(&io, 1) == 0 && f.last == 0xfd5ec000u && f.grf == 0xfffe);
    assert(display_grf_rgb888(&io, 0) == 0 && f.last == 0xfd5a4000u && f.grf == 0xff50);
    f.reject = 1;
    assert(display_grf_dphy(&io, 0) == 0); /* bit already clear */
    f.grf = 1;
    assert(display_grf_dphy(&io, 0) == -3);
    io.authorized = 0;
    assert(display_grf_rgb888(&io, 1) == -1);
    return 0;
}

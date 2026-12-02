#include <assert.h>
#include "rk3588_display_platform.h"
struct fake
{
    uint32_t repair, memory, idle, host_gate, host_sel, ref_sel;
    unsigned reads;
};
static int rd(void *p, uintptr_t a, uint32_t *v)
{
    struct fake *f = p;
    f->reads++;
    *v = 0;
    switch (a)
    {
        case 0xfd8d8290:
            *v = f->repair;
            break;
        case 0xfd8d81f8:
            *v = f->memory;
            break;
        case 0xfd8d8120:
            *v = f->idle;
            break;
        case 0xfd7c08d4:
            *v = f->host_gate;
            break;
        case 0xfd7c04c8:
        case 0xfd7c04cc:
            *v = f->host_sel;
            break;
        case 0xfd7f0338:
            *v = f->ref_sel;
            break;
    }
    return 0;
}
int main(void)
{
    struct rk_display_write w;
    assert(rk_display_reset_plan(0, RK_PHY_MASTER, 1, &w) == 0 && w.addr == 0xfd7f0a10 &&
           w.value == 0x00080008);
    assert(rk_display_reset_plan(1, RK_PHY_MASTER, 0, &w) == 0 && w.addr == 0xfd7f0a10 &&
           w.value == 0x00200000);
    assert(rk_display_reset_plan(0, RK_PHY_APB, 1, &w) == 0 && w.addr == 0xfd7c0a0c &&
           w.value == 0x40004000);
    assert(rk_display_reset_plan(1, RK_DSI_APB, 0, &w) == 0 && w.addr == 0xfd7c0ad4 &&
           w.value == 0x00200000);
    assert(rk_display_reset_plan(2, RK_DSI_APB, 0, &w) < 0);
    const uint32_t rates[4] = {1200000000, 1000000000, 0, 0};
    struct fake f = {.repair = 1u << 16, .host_sel = 14};
    struct rk_display_snapshot s;
    assert(rk_display_preflight(0, rates, rd, &f, &s) == 0 && s.sys_hz == 80000000 &&
           s.blockers == 0 && f.reads == 16);
    f.repair = 0;
    f.memory = 1u << 25;
    f.idle = 1u << 13;
    f.host_gate = 1u << 4;
    f.ref_sel = 1;
    assert(rk_display_preflight(0, rates, rd, &f, &s) == 0);
    assert((s.blockers & 47u) == 47u);
    return 0;
}

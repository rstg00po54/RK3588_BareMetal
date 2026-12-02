#include <assert.h>
#include "vop_mmu.h"
struct fake
{
    uint32_t vp[4], status[2];
    unsigned writes, stall, elapsed;
};
static int rd(void *p, uintptr_t a, uint32_t *v)
{
    struct fake *f = p;
    for (unsigned i = 0; i < 4; i++)
        if (a == 0xfdd90c00u + 0x100 * i)
        {
            *v = f->vp[i];
            return 0;
        }
    for (unsigned i = 0; i < 2; i++)
    {
        if (a == 0xfdd97e04u + 0x100 * i)
        {
            *v = f->status[i];
            return 0;
        }
        if (a == 0xfdd97e0cu + 0x100 * i)
        {
            *v = 0x12345678;
            return 0;
        }
    }
    return -1;
}
static int wr(void *p, uintptr_t a, uint32_t v)
{
    struct fake *f = p;
    assert(v == 1);
    f->writes++;
    for (unsigned i = 0; i < 2; i++)
        if (a == 0xfdd97e08u + 0x100 * i)
        {
            if (!f->stall)
                f->status[i] &= ~1u;
            return 0;
        }
    return -1;
}
static void delay(void *p, unsigned us)
{
    ((struct fake *)p)->elapsed += us;
}
int main(void)
{
    struct fake f = {.vp = {0x80000000, 0x80000000, 0x80000000, 0x80000000}, .status = {25, 25}};
    struct vop_mmu_io io = {{&f, rd, wr, 1}, delay, 1};
    struct vop_mmu_snapshot s;
    assert(vop_mmu_disable_paging(&io, &s) == 0 && f.writes == 2 && s.status[0] == 24 &&
           s.status[1] == 24);
    assert(vop_mmu_disable_paging(&io, &s) == 0 && f.writes == 2);
    f.vp[2] = 0;
    assert(vop_mmu_disable_paging(&io, &s) == -4 && s.active_vps == 4 && f.writes == 2);
    f.vp[2] = 0x80000000;
    f.status[1] = 27;
    assert(vop_mmu_disable_paging(&io, &s) == -4 && s.unsafe_mmus == 2 &&
           s.fault_addr[1] == 0x12345678);
    f.status[1] = 25;
    f.stall = 1;
    assert(vop_mmu_disable_paging(&io, &s) == -3 && f.elapsed == 1000 && f.writes == 3);
    io.dma_quiesced = 0;
    assert(vop_mmu_disable_paging(&io, &s) == -1 && f.writes == 3);
    return 0;
}

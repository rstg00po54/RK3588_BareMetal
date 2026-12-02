#include <assert.h>
#include "vop_pmu.h"
#define B(n) (1u << (n))
#define BUS (B(13) | B(14))
struct fake
{
    uint32_t pwr, mem, repair, chain, req, ack, idle, gates;
    unsigned writes, elapsed, stall;
};
static int rd(void *p, uintptr_t a, uint32_t *v)
{
    struct fake *f = p;
    switch (a)
    {
        case 0xfd8d8150:
            *v = f->pwr;
            break;
        case 0xfd8d81f8:
            *v = f->mem;
            break;
        case 0xfd8d8290:
            *v = f->repair;
            break;
        case 0xfd8d81f0:
            *v = f->chain;
            break;
        case 0xfd8d810c:
            *v = f->req;
            break;
        case 0xfd8d8118:
            *v = f->ack;
            break;
        case 0xfd8d8120:
            *v = f->idle;
            break;
        case 0xfd7c08d0:
            *v = f->gates;
            break;
        default:
            return -1;
    }
    return 0;
}
static int wr(void *p, uintptr_t a, uint32_t v)
{
    struct fake *f = p;
    f->writes++;
    switch (a)
    {
        case 0xfd8d8150:
            assert(v == 0x20000);
            f->pwr = 0;
            if (f->stall != 1)
            {
                f->chain = B(25);
                f->repair = B(16);
            }
            if (f->mem & B(25))
                f->mem = 0;
            break;
        case 0xfd8d81a4:
            assert(v == 0x20002 || v == 0x20000);
            f->mem = (v & 2) ? B(25) : 0;
            break;
        case 0xfd8d810c:
            assert(v == 0x60000000);
            f->req = 0;
            if (f->stall != 2)
                f->ack = f->idle = 0;
            break;
        default:
            return -1;
    }
    return 0;
}
static void delay(void *p, unsigned us)
{
    ((struct fake *)p)->elapsed += us;
}
static struct fake cold(int retained)
{
    return (struct fake){
        .pwr = B(1), .mem = retained ? 0 : B(25), .req = BUS, .ack = BUS, .idle = BUS};
}
int main(void)
{
    struct fake f = cold(0);
    struct vop_pmu_result r;
    struct vop_pmu_io io = {&f, rd, wr, delay, 1};
    assert(vop_pmu_power_on(&io, &r) == 0 && r.step == VOP_PMU_DONE && f.writes == 2 &&
           !r.memory_cycle);
    assert(vop_pmu_power_on(&io, &r) == 0 && r.already_on && r.writes == 0 && f.writes == 2);
    f = cold(0);
    f.req = 0;
    assert(vop_pmu_power_on(&io, &r) == 0 && r.step == VOP_PMU_DONE && f.writes == 2);
    f = cold(1);
    assert(vop_pmu_power_on(&io, &r) == 0 && r.memory_cycle && r.wait_us == 20 && f.writes == 4);
    f = cold(0);
    f.stall = 1;
    assert(vop_pmu_power_on(&io, &r) == -3 && r.step == VOP_PMU_REPAIR && r.wait_us == 10000 &&
           f.writes == 1);
    f = cold(0);
    f.stall = 2;
    assert(vop_pmu_power_on(&io, &r) == -3 && r.step == VOP_PMU_IDLE_ACK && r.wait_us == 10000 &&
           f.writes == 2);
    f = cold(1);
    f.stall = 1;
    assert(vop_pmu_power_on(&io, &r) == -3 && r.step == VOP_PMU_CHAIN && f.writes == 1);
    f = cold(0);
    f.gates = B(9);
    assert(vop_pmu_power_on(&io, &r) == -4 && !f.writes);
    f = cold(0);
    f.idle = B(13);
    assert(vop_pmu_power_on(&io, &r) == -4 && !f.writes);
    io.authorized = 0;
    assert(vop_pmu_power_on(&io, &r) == -1 && !f.writes);
    return 0;
}

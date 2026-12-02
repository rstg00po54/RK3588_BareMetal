#include <assert.h>
#include "dcphy_tx.h"
struct fake {
    uint32_t regs[0x800 / 4];
    unsigned elapsed, writes;
    int lock, master;
};
static int rd(void *p, uint16_t o, uint32_t *v) {
    struct fake *f = p;
    *v = (o == 0x140) ? (uint32_t)f->lock : f->regs[o / 4];
    return 0;
}
static int wr(void *p, uint16_t o, uint32_t v) {
    struct fake *f = p;
    f->regs[o / 4] = v;
    f->writes++;
    return 0;
}
static int rst(void *p, enum dcphy_reset r, int a) {
    struct fake *f = p;
    if (r == DCPHY_MASTER_RESET)
        f->master = a;
    return 0;
}
static void delay(void *p, unsigned us) {
    ((struct fake *)p)->elapsed += us;
}
int main(void) {
    struct fake f = {0};
    struct dcphy_io io = {&f, rd, wr, rst, delay};
    assert(dcphy_tx_start(&io, 24000000, 900000000, 4) == -1 && !f.writes);
    f.lock = 1;
    assert(dcphy_tx_start(&io, 24000000, 960000000, 4) == 0);
    assert(f.regs[0x100 / 4] & 0x1000);
    assert(f.regs[0x334 / 4] == 0x0f26 && f.regs[0x434 / 4] == 0x0527);
    assert(f.regs[0x300 / 4] & 1 && f.regs[0x700 / 4] & 1 && !f.master);
    assert(f.elapsed == 101);
    f = (struct fake){0};
    assert(dcphy_tx_start(&io, 24000000, 960000000, 4) == -3);
    assert(!(f.regs[0x100 / 4] & 0x1000) && !(f.regs[0x700 / 4] & 1) && f.master);
    assert(f.elapsed == 20001);
    return 0;
}

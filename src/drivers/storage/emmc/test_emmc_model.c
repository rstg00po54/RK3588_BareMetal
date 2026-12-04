#include "rk3588_emmc.h"
#include <assert.h>
#include <stdio.h>

struct write_op {
    uint32_t addr, val;
};
struct model {
    struct write_op ops[32];
    unsigned count, delays;
    uint32_t dll;
};
static uint32_t rd(void *p, uint32_t a) {
    struct model *m = p;
    if (a == 0xfe2e0840u)
        return m->dll;
    if (a == 0xfe0300a8u)
        return 0xa5a51234u;
    if (a == 0xfe2e052cu)
        return 0x100u;
    assert(0);
    return 0;
}
static void wr(void *p, uint32_t a, uint32_t v) {
    struct model *m = p;
    assert(m->count < 32);
    m->ops[m->count++] = (struct write_op){a, v};
}
static void delay(void *p, uint32_t us) {
    ((struct model *)p)->delays += us;
}
static void check(struct model *m, unsigned i, uint32_t a, uint32_t v) {
    assert(i < m->count);
    assert(m->ops[i].addr == a && m->ops[i].val == v);
}
int main(void) {
    static const struct {
        uint32_t hz, source, divider, word;
    } cases[] = {{375000, 2, 64, 0xff00bf00u},   {23999999, 2, 64, 0xff00bf00u},
                 {24000000, 2, 1, 0xff008000u},  {50000000, 0, 12, 0xff000b00u},
                 {100000000, 0, 6, 0xff000500u}, {150000000, 1, 5, 0xff004400u},
                 {200000000, 0, 3, 0xff000200u}};
    struct rk3588_emmc_clock clk;
    assert(rk3588_emmc_clock_plan(0, &clk) == 1);
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        assert(!rk3588_emmc_clock_plan(cases[i].hz, &clk));
        assert(clk.source == cases[i].source && clk.divider == cases[i].divider);
        assert(clk.cru_value == cases[i].word);
    }
    struct model m = {0};
    struct rk3588_emmc_io io = {&m, rd, wr, delay};
    assert(!rk3588_emmc_iomux(&io));
    assert(m.count == 4);
    check(&m, 0, 0xfd5f8040u, 0xffff1111u);
    check(&m, 1, 0xfd5f8058u, 0xffff1111u);
    check(&m, 2, 0xfd5f805cu, 0xffff1111u);
    check(&m, 3, 0xfe0300a8u, 0x1234u);

    m = (struct model){0};
    assert(!rk3588_emmc_clock_set(&io, 200000000));
    check(&m, 0, 0xfd7c0434u, 0xff000200u);
    assert(rk3588_emmc_clock_set(&io, 0) == 1 && m.count == 1);

    m = (struct model){0};
    assert(!rk3588_emmc_phy_set(&io, 375000, 0, 4));
    assert(m.count == 7);
    check(&m, 4, 0xfe2e0804u, 0x80000000u);
    check(&m, 6, 0xfe2e052cu, 0);

    m = (struct model){.dll = 0x100};
    assert(!rk3588_emmc_phy_set(&io, 200000000, 9, 4));
    assert(m.count == 8 && m.delays == 2);
    check(&m, 5, 0xfe2e0800u, 0x50201u);
    check(&m, 6, 0xfe2e0804u, 0x88000000u);
    check(&m, 7, 0xfe2e0808u, 0x2900000cu);

    m = (struct model){.dll = 0x100};
    assert(!rk3588_emmc_phy_set(&io, 200000000, 10, 4));
    assert(m.count == 10);
    check(&m, 9, 0xfe2e0810u, 0x59000006u);

    m = (struct model){0};
    assert(rk3588_emmc_phy_set(&io, 200000000, 9, 4) == -2);
    assert(m.count == 6 && m.delays == 6);
    m = (struct model){.dll = 0x100};
    assert(!rk3588_emmc_hs200_phy(&io, 4));
    assert(m.count == 9);
    check(&m, 3, 0xfe2e0540u, 0x001f0000u);
    check(&m, 5, 0xfe2e0800u, 0x00050201u);
    check(&m, 7, 0xfe2e0808u, 0x29000010u);
    m = (struct model){0};
    assert(rk3588_emmc_hs200_phy(&io, 4) == -2 && m.count == 6);
    puts("RK3588 eMMC IO/clock/PHY MODEL PASS");
    return 0;
}

#include <assert.h>
#include "dsi2_uboot_plan.h"
int main(void) {
    struct dsi2_uboot_config c = {4,     0,      80000000, 120000000, 960000000, 60000,
                                  65000, 100000, 80000,    100000,    1};
    struct dsi2_uboot_plan p;
    assert(dsi2_uboot_manual_plan(&c, &p) == 0);
    assert(p.phy_mode == 0x130 && p.phy_clk == 0x201);
    assert(p.ipi_ratio == 0x20000 && p.sys_ratio == 0xc000);
    assert(p.general == 3 && p.vcid == 0);
    assert(p.lp2hs > 0 && p.hs2lp > 0);
    c.sys_hz = 100000000;
    assert(dsi2_uboot_manual_plan(&c, &p) < 0);
    c.sys_hz = 80000000;
    c.lanes = 5;
    assert(dsi2_uboot_manual_plan(&c, &p) < 0);
    return 0;
}

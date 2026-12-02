#include <assert.h>
#include "dsi2_core.h"
int main(void)
{
    struct dsi2_packet p;
    struct dsi2_cru_plan c;
    const uint8_t a[] = {0x11}, b[] = {0x3a, 0x77}, d[] = {0xb0, 1, 2, 3, 4};
    assert(dsi2_dcs_packet(0, 1, a, 1, &p) == 0 && p.header == 0x01001105 && p.payload_len == 0);
    assert(dsi2_dcs_packet(0, 1, b, 2, &p) == 0 && p.header == 0x01773a15);
    assert(dsi2_dcs_packet(2, 0, d, 5, &p) == 0 && p.header == 0x000005b9 && p.payload_len == 5);
    assert(dsi2_payload_word(d, 4) == 0x030201b0);
    assert(dsi2_payload_word(d + 4, 1) == 4);
    assert(dsi2_dcs_packet(4, 0, a, 1, &p) < 0);
    assert(dsi2_dcs_packet(0, 0, a, 0, &p) < 0);
    assert(dsi2_clock_plan(0, 0, 8, &c) == 0 && c.select_addr == 0xfd7c04c8 &&
           c.gate_enable == 0x00500000 && c.apb_assert == 0x00100010);
    assert(dsi2_clock_plan(1, 3, 128, &c) == 0 && c.select_addr == 0xfd7c04cc &&
           c.select_write == 0x01ff01ff && c.gate_enable == 0x00a00000);
    assert(dsi2_clock_plan(1, 0, 0, &c) < 0);
    return 0;
}

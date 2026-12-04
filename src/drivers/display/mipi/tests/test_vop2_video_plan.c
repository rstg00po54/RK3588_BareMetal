#include <assert.h>
#include "vop2_video_plan.h"
int main(void) {
    struct display_mode m = {800, 480, 40, 48, 40, 13, 3, 29, 32000000};
    struct vop2_video_plan p;
    assert(vop2_video_plan(0, &m, 800000000, 4, &p) == 0);
    assert(p.vop_count == 7 && p.dsi_count == 10 && p.cfg_done == 0x48004);
    assert(p.dclk_hz == 32000000 && p.ipi_hz == 8000000);
    assert(p.vop[0].value == 0x40 && p.vop[2].value == 0xa);
    assert(p.vop[3].value == ((928u << 16) | 48));
    assert(p.vop[4].value == ((88u << 16) | 888));
    assert(p.dsi[2].value == 75u * 65536);
    assert(vop2_video_plan(1, &m, 800000000, 4, &p) == 0 && p.vop[0].value == 0x80);
    assert(vop2_video_plan(0, &m, 80000000, 1, &p) < 0);
    m.vbp = 1024;
    assert(vop2_video_plan(0, &m, 800000000, 4, &p) < 0);
    return 0;
}

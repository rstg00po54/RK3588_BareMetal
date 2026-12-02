#include <assert.h>
#include "esmart0.h"
int main(void)
{
    struct display_mode m = {16, 2, 8, 8, 8, 2, 2, 2, 32000000};
    uint32_t fb[40] = {0};
    struct esmart0_fb f = {0x10000000, 16, 2, 80, sizeof fb};
    struct esmart0_plan p;
    assert(esmart0_make_plan(&m, &f, &p) == 0 && p.count == 24 && p.required_bytes == 160);
    assert(p.regs[2].offset == 0x608 && p.regs[2].value == 0x02007088);
    assert(p.regs[18].offset == 0x1810 && p.regs[18].mask == 0x533e && p.regs[18].value == 0);
    assert(p.regs[19].offset == 0x181c && p.regs[19].value == 20);
    assert(p.regs[20].value == 0x10000000 && p.regs[21].value == 0x1000f);
    assert(esmart0_colorbars(&f, fb, sizeof fb) == 0);
    assert(fb[0] == 0xffffffff && fb[2] == 0xffffff00 && fb[10] == 0xffff0000);
    assert(fb[14] == 0xff000000 && fb[19] == 0xff000000 && fb[20] == 0xffffffff);
    assert(esmart0_colorbars(&f, fb, sizeof fb - 4) < 0);
    f.dma = 0xffffff80;
    assert(esmart0_make_plan(&m, &f, &p) < 0);
    f.dma = 0x10000000;
    f.stride_bytes = 60;
    assert(esmart0_make_plan(&m, &f, &p) < 0);
    return 0;
}

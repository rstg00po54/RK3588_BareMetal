#include "fb_draw.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    uint32_t p[4 * 6];
    for (unsigned i = 0; i < 24; i++)
        p[i] = 0xdeadbeefu;
    struct fb_surface s = {p, 5, 4, 24, sizeof(p)};
    assert(!fb_quadrants(&s));
    assert(p[0] == 0xffff0000u && p[2] == 0xff00ff00u);
    assert(p[12] == 0xff0000ffu && p[14] == 0xffffffffu);
    for (unsigned y = 0; y < 4; y++)
        assert(p[y * 6 + 5] == 0xdeadbeefu);
    assert(!fb_fill_rect(&s, 4, 3, UINT32_MAX, UINT32_MAX, 0xff123456u));
    assert(p[22] == 0xff123456u && p[23] == 0xdeadbeefu);
    assert(!fb_fill_rect(&s, UINT32_MAX, 0, 1, 1, 0));
    s.bytes = 4;
    assert(fb_clear(&s, 0) == -1);
    s.bytes = sizeof(p);
    s.stride = 0;
    assert(fb_clear(&s, 0) == -1);
    puts("fb_draw tests PASS");
    return 0;
}

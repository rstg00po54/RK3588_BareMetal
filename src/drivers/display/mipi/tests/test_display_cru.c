#include <assert.h>
#include "display_cru.h"
struct fake {
    uintptr_t addr[32];
    uint32_t val[32];
    unsigned n, writes;
    int reject;
};
static unsigned slot(struct fake *f, uintptr_t a) {
    for (unsigned i = 0; i < f->n; i++)
        if (f->addr[i] == a)
            return i;
    assert(f->n < 32);
    f->addr[f->n] = a;
    return f->n++;
}
static int rd(void *p, uintptr_t a, uint32_t *v) {
    struct fake *f = p;
    *v = f->val[slot(f, a)];
    return 0;
}
static int wr(void *p, uintptr_t a, uint32_t v) {
    struct fake *f = p;
    unsigned i = slot(f, a);
    uint32_t m = v >> 16;
    f->writes++;
    assert(a >= 0xfd7c0000u && a < 0xfd7c1000u);
    if (!f->reject)
        f->val[i] = (f->val[i] & ~m) | (v & m);
    return 0;
}
int main(void) {
    const struct display_pll_rates r = {1200000000, 1000000000, 640000000, 0, 800000000};
    struct display_cru_plan p;
    assert(display_cru_make_plan(0, &r, 32000000, 80000000, &p) == 0);
    assert(p.pixel_parent == 2 && p.pixel_div == 20 && p.sys_parent == 0 && p.sys_div == 15);
    assert(p.link[2].addr == 0xfd7c04c0 && p.link[2].value == 0x187f0053);
    assert(p.link[3].value == 0x01ff000e);
    assert(display_cru_make_plan(1, &r, 32000000, 80000000, &p) == 0 &&
           p.link[3].addr == 0xfd7c04cc);
    assert(display_cru_make_plan(0, &r, 33333332, 80000000, &p) < 0);
    struct fake f = {0};
    struct display_cru_io io = {&f, rd, wr, 1};
    f.val[slot(&f, 0xfd7c08d0)] = 0xffff;
    assert(display_cru_enable_roots(&io) == 0 && f.writes == 1);
    assert(display_cru_enable_link(&io, 0, &r, 32000000, 80000000) == -3 && f.writes == 1);
    f.val[slot(&f, 0xfd8d8290)] = 1u << 16;
    f.val[slot(&f, 0xfd7c04c0)] = 0xffff;
    assert(display_cru_enable_link(&io, 0, &r, 32000000, 80000000) == 0 && f.writes == 8);
    assert(f.val[slot(&f, 0xfd7c04c0)] == ((0xffffu & ~0x187fu) | 0x53u));
    f.val[slot(&f, 0xfd7f0338)] = 1;
    assert(display_cru_enable_link(&io, 0, &r, 32000000, 80000000) == -3 && f.writes == 8);
    f.val[slot(&f, 0xfd7f0338)] = 0;
    f.reject = 1;
    assert(display_cru_enable_link(&io, 0, &r, 32000000, 80000000) == -3 && f.writes == 9);
    io.authorized = 0;
    assert(display_cru_enable_roots(&io) == -1);
    return 0;
}

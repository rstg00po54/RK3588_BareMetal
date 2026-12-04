/* SPDX-License-Identifier: GPL-2.0-only */
/* EBF410125 显示会话：保留实机验证的寄存器顺序。
 * 不依赖 DAP1 或绘图实现；当前仍要求冷启动状态。 */
#include "display_session.h"
#include "boards/lubancat4io_ebf410125.h"

#define VOP 0xfdd90000ul
#define DSI 0xfde20000ul
#define PHY 0xfeda0000ul
#define FW 0xfe030000ul
#define FB 0x10000000ul
#define FB_END 0x10800000ul
#define FB_WIDTH 1080u
#define FB_HEIGHT 1920u
#define FB_STRIDE (FB_WIDTH * 4u)
#define FB_BYTES (FB_STRIDE * FB_HEIGHT)
_Static_assert(FB_BYTES <= FB_END - FB, "framebuffer exceeds reserved memory");
#define GPIO0 0xfd8a0000ul
#define GPIO1 0xfec20000ul
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

struct reg {
    uintptr_t a;
    uint32_t v;
};
struct check {
    uintptr_t a;
    uint32_t mask, want;
};
struct maskreg {
    uint32_t off, mask, value;
};
static void barrier(void) {
    __asm__ volatile("dsb sy" ::: "memory");
}
static uint32_t rd(uintptr_t a) {
    return *(volatile uint32_t *)a;
}
static void wr(uintptr_t a, uint32_t v) {
    *(volatile uint32_t *)a = v;
    barrier();
}
static void upd(uintptr_t a, uint32_t m, uint32_t v) {
    wr(a, (rd(a) & ~m) | v);
}
static void logval(struct display_session *s, const char *msg, uint32_t v) {
    char buf[10];
    for (unsigned i = 0; i < 8; ++i)
        buf[i] = "0123456789abcdef"[(v >> (28 - 4 * i)) & 15];
    buf[8] = '\n';
    buf[9] = 0;
    s->log(msg);
    s->log(buf);
}
static uint64_t ticks(void) {
    uint64_t t;
    __asm__ volatile("isb; mrs %0,cntpct_el0" : "=r"(t));
    return t;
}
static int delay(unsigned us) {
    uint64_t start = ticks(), n = (uint64_t)us * 24u;
    /* Large delays are split by the caller; finite even with a stopped timer. */
    for (unsigned i = 0; i < 50000000u; ++i)
        if (ticks() - start >= n)
            return 0;
    return -1;
}
static int wait(struct display_session *s, uintptr_t a, uint32_t m, uint32_t v, unsigned us) {
    uint64_t start = ticks();
    for (unsigned i = 0; i < 0x800000u; ++i) {
        if ((rd(a) & m) == v)
            return 0;
        if (ticks() - start >= (uint64_t)us * 24)
            break;
    }
    logval(s, "[mipi-c] timeout register ", (uint32_t)a);
    logval(s, "[mipi-c] last value ", rd(a));
    return -1;
}
static int checks(struct display_session *s, const struct check *p, unsigned n) {
    for (unsigned i = 0; i < n; ++i)
        if ((rd(p[i].a) & p[i].mask) != p[i].want) {
            logval(s, "[mipi-c] refused register ", (uint32_t)p[i].a);
            logval(s, "[mipi-c] value ", rd(p[i].a));
            return -1;
        }
    return 0;
}
static void writes(const struct reg *p, unsigned n) {
    for (unsigned i = 0; i < n; ++i)
        wr(p[i].a, p[i].v);
}
static int power_and_clocks(struct display_session *s) {
    static const struct check cold[] = {{0xfd7c08d0, 0x30f, 0},
                                        {0xfd7c04cc, 0x200, 0},
                                        {0xfd7c0280, 0xc, 4},
                                        {0xfd7c01c0, 0x3ff, 198},
                                        {0xfd7c01c4, 0x21ff, 0x82},
                                        {0xfd7c01c8, 0xffff, 0},
                                        {0xfd7c01d8, 0x8000, 0x8000},
                                        {0xfd7c04b8, 0x3fff, 0x40},
                                        {0xfd8d8150, 2, 2},
                                        {0xfd8d8290, 0x10000, 0},
                                        {0xfd8d81f8, 0x02000000, 0x02000000},
                                        {0xfd8d8118, 0x6000, 0x6000},
                                        {0xfd8d8120, 0x6000, 0x6000}};
    static const struct check link[] = {{0xfd7c08d4, 0xf0, 0},   {0xfd7c0ad0, 0x3f0, 0},
                                        {0xfd7c0ad4, 0x3fa, 0},  {0xfd7c0804, 2, 0},
                                        {0xfd7c080c, 0x4000, 0}, {0xfd7c0810, 8, 0},
                                        {0xfd7c0a0c, 0xc800, 0}, {0xfd7c0a10, 0x19, 0},
                                        {0xfd7f0810, 8, 0},      {0xfd7f0338, 0x1ff, 0}};
    uint32_t req = rd(0xfd8d810c) & 0x6000;
    if (checks(s, cold, COUNT(cold)) || (req && req != 0x6000))
        return -1;
    wr(0xfd7c04b8, 0x00ff0002);
    if (wait(s, 0xfd7c04b8, 0xff, 2, 10000))
        return -1;
    wr(0xfd8d8150, 0x20000);
    if (wait(s, 0xfd8d8290, 0x10000, 0x10000, 10000) || wait(s, 0xfd8d81f8, 0x02000000, 0, 10000))
        return -1;
    wr(0xfd8d810c, 0x60000000);
    if (wait(s, 0xfd8d8118, 0x6000, 0, 10000) || wait(s, 0xfd8d8120, 0x6000, 0, 10000) ||
        checks(s, link, COUNT(link)))
        return -1;
    wr(0xfd7c04c8, 0x01ff0005);
    wr(0xfd7c04cc, 0x01ff0005);
    if (wait(s, 0xfd7c04c8, 0x1ff, 5, 10000) || wait(s, 0xfd7c04cc, 0x1ff, 5, 10000))
        return -1;
    s->log("[mipi-c] power_and_clocks(): pass\n");
    return 0;
}
static int gpio_version(uint32_t v) {
    return v == 0x01000c2b || v == 0x0101157c || v == 0x010219c8;
}
static int panel_gpio(struct display_session *s) {
    static const struct reg setup[] = {{GPIO1, 0x40000},         {GPIO1 + 8, 0x40004},
                                       {0xfd5f8020, 0x0f000000}, {GPIO0, 0x80000000},
                                       {GPIO0 + 8, 0x80008000},  {0xfd5f4000, 0xf0000000},
                                       {0xfd5f800c, 0xf0000000}, {GPIO1 + 4, 0x10000},
                                       {GPIO1 + 12, 0x10001},    {0xfd5f8030, 0xf0000}};
    static const struct check verify[] = {{0xfd5f8020, 0xf00, 0},    {GPIO1 + 8, 4, 4},
                                          {GPIO1 + 0x70, 4, 0},      {0xfd5f4000, 0xf000, 0},
                                          {0xfd5f800c, 0xf000, 0},   {GPIO0 + 8, 0x8000, 0x8000},
                                          {GPIO0 + 0x70, 0x8000, 0}, {0xfd5f8030, 0xf, 0},
                                          {GPIO1 + 12, 1, 1},        {GPIO1 + 0x70, 0x10000, 0}};
    if ((rd(0xfd7f0814) & 32) || (rd(0xfd7c0840) & 0x4000) || !gpio_version(rd(GPIO0 + 0x78)) ||
        !gpio_version(rd(GPIO1 + 0x78)))
        return -1;
    s->panel = 1;
    writes(setup, COUNT(setup));
    if (checks(s, verify, COUNT(verify)) || delay(20000))
        return -1;
    wr(GPIO1 + 4, 0x10001);
    if (!(rd(GPIO1 + 0x70) & 0x10000) || delay(16000))
        return -1;
    wr(GPIO0, 0x80008000);
    if (!(rd(GPIO0 + 0x70) & 0x8000) || delay(50000))
        return -1;
    s->log("[mipi-c] panel_gpio(): pass\n");
    return 0;
}
static int host_phy(struct display_session *s) {
    static const struct reg host[] = {
        {DSI + 0x10, 7},       {DSI + 0xc, 0},         {DSI + 0x24, 1},
        {DSI + 0x100, 0x130},  {DSI + 0x104, 0x301},   {DSI + 0x134, 0x1d3aa},
        {DSI + 0x13c, 0x9b27}, {DSI + 0x10c, 0xc5330}, {DSI + 0x114, 0xa99a1},
        {DSI + 0x200, 2},      {DSI + 0x204, 0}};
    static const struct reg phy[] = {
        {PHY, 0x10},          {PHY + 4, 0x110},      {PHY + 8, 0x3223},    {PHY + 0x104, 0},
        {PHY + 0x114, 0x500}, {PHY + 0x11c, 0xf000}, {PHY + 0x120, 0xf000}};
    if ((rd(DSI + 0xc) & 1) || (rd(0xfd5e8000) & 1) || (rd(PHY + 0x100) & 0x1000) ||
        (rd(PHY + 0x140) & 1))
        return -1;
    for (unsigned i = 0; i < 5; i++)
        if (rd(PHY + 0x300 + 0x100 * i) & 1)
            return -1;
    wr(0xfd7c0ad4, 0x00100010);
    if (!(rd(0xfd7c0ad4) & 16) || delay(20))
        return -1;
    wr(0xfd7c0ad4, 0x00100000);
    if (rd(0xfd7c0ad4) & 16)
        return -1;
    s->host = 1;
    wr(DSI + 0x10, 0);
    if (delay(100))
        return -1;
    writes(host, COUNT(host));
    for (unsigned i = 0x404; i <= 0x464; i += 0x10)
        wr(DSI + i, 0);
    if (rd(DSI + 0x100) != 0x130 || rd(DSI + 0x104) != 0x301)
        return -1;
    wr(0xfd7f0a10, 0x00080008);
    if (!(rd(0xfd7f0a10) & 8))
        return -1;
    s->phy = 1;
    writes(phy, COUNT(phy));
    upd(PHY + 0x100, 0x73f, 0x201);
    upd(PHY + 0x108, 0x3ff, 0x50);
    upd(PHY + 0x110, 0x800, 0);
    wr(PHY + 0x300, 0xf000);
    for (unsigned i = 0; i < 5; i++) {
        uintptr_t a = PHY + 0x300 + 0x100 * i;
        wr(a + 8, i ? 0x7100 : 0x71bb);
        wr(a + 0x30, 0x11d0);
        wr(a + 0x34, i ? 0x527 : 0xf26);
        wr(a + 0x38, i ? 0x534 : 0x53b);
        wr(a + 0x3c, i ? 0x30 : 3);
        wr(a + 0x40, 0x1f4);
    }
    upd(PHY + 0x100, 0x1000, 0x1000);
    if (wait(s, PHY + 0x140, 1, 1, 20000))
        return -1;
    for (unsigned i = 0; i < 5; i++) {
        uintptr_t a = PHY + 0x300 + 0x100 * (i ? 5 - i : 0);
        wr(a + 4, 0x2000);
        upd(a, 1, 1);
    }
    wr(0xfd7f0a10, 0x00080000);
    if ((rd(0xfd7f0a10) & 8) || delay(100))
        return -1;
    for (unsigned i = 0; i < 5; i++)
        if (wait(s, PHY + 0x300 + 0x100 * i, 3, 3, 10000))
            return -1;
    if (wait(s, PHY + 0x140, 1, 1, 10000))
        return -1;
    wr(DSI + 0xc, 1);
    wr(DSI + 0x18, 2);
    if (wait(s, DSI + 0x1c, 7, 2, 20000) || wait(s, DSI + 0x20, 0x30000, 0, 10000))
        return -1;
    s->log("[mipi-c] host_phy(): pass\n");
    return 0;
}
static int irq_ok(struct display_session *s) {
    static const uint16_t off[] = {0x14, 0x400, 0x410, 0x420, 0x430, 0x440, 0x450, 0x460};
    for (unsigned i = 0; i < COUNT(off); i++)
        if (rd(DSI + off[i])) {
            logval(s, "[mipi-c] dsi irq ", off[i]);
            return -1;
        }
    return 0;
}
static int packets(struct display_session *s, const uint8_t *p, size_t n) {
    upd(DSI + 0x20c, 0x100000, 0x100000);
    while (n) {
        if (n < 3 || !p[2] || p[2] > n - 3)
            return -1;
        unsigned t = p[0], ms = p[1], len = p[2];
        if (wait(s, DSI + 0x20, 0x30000, 0, 10000))
            return -1;
        uint32_t hdr = t;
        if (t == 0x39) {
            hdr |= len << 8;
            for (unsigned i = 0; i < len; i += 4) {
                uint32_t w = 0;
                for (unsigned j = 0; j < 4 && i + j < len; j++)
                    w |= (uint32_t)p[3 + i + j] << (8 * j);
                wr(DSI + 0x2c4, w);
            }
        } else if ((t == 5 && len == 1) || (t == 0x15 && len == 2)) {
            hdr |= (uint32_t)p[3] << 8;
            if (len == 2)
                hdr |= (uint32_t)p[4] << 16;
        } else
            return -1;
        wr(DSI + 0x2c0, hdr | 0x1000000);
        if (wait(s, DSI + 0x20, 0x30000, 0, 10000) || irq_ok(s))
            return -1;
        while (ms) {
            unsigned d = ms > 50 ? 50 : ms;
            if (delay(d * 1000))
                return -1;
            ms -= d;
        }
        p += len + 3;
        n -= len + 3;
    }
    return 0;
}
static int panel_read(struct display_session *s) {
    if (wait(s, DSI + 0x20, 0x70000, 0, 10000))
        return -1;
    wr(DSI + 0x2c0, 0x01000137);
    if (wait(s, DSI + 0x20, 0x30000, 0, 10000))
        return -1;
    wr(DSI + 0x2c0, 0x01000a06);
    if (wait(s, DSI + 0x20, 0x30000, 0, 20000) || wait(s, DSI + 0x20, 0x40000, 0x40000, 20000))
        return -1;
    uint32_t h = rd(DSI + 0x2c8), v;
    if ((h & 255) == 0x21)
        v = (h >> 8) & 255;
    else if ((h & 255) == 0x1c && ((h >> 8) & 0xffff) == 1)
        v = rd(DSI + 0x2cc) & 255;
    else
        return -1;
    logval(s, "[mipi-c] panel power mode ", v);
    if (irq_ok(s) || wait(s, DSI + 0x20, 0x70000, 0, 10000))
        return -1;
    s->panel_ready = 1;
    return 0;
}
static int commit(struct display_session *s) {
    wr(VOP, 0x48004);
    return wait(s, VOP, 4, 0, 80000);
}
static int video_start(struct display_session *s) {
    static const struct check pre[] = {
        {VOP + 0x60, 0x8f00, 0x8f00},          {VOP + 0x28, ~0u, 0},    {VOP + 0xc0, ~0u, 0},
        {VOP + 0xe00, 0x80000000, 0x80000000}, {0xfd7c08d0, 0x1000, 0}, {0xfd7c08d4, 2, 0}};
    static const struct reg vop[] = {
        {VOP + 0xe00, 0x80000000}, {VOP + 0xe0c, 5},          {VOP + 0xe04, 0},
        {VOP + 0xe08, 0},          {VOP + 0xe30, 0x0251000a}, {VOP + 0xe3c, 0x10001000},
        {VOP + 0xe2c, 0},          {VOP + 0xe34, 0x1e0456},   {VOP + 0xe38, 0x190799},
        {VOP + 0xe40, 0},          {VOP + 0xe48, 0x460000a},  {VOP + 0xe4c, 0x1e0456},
        {VOP + 0xe50, 0x7a30005},  {VOP + 0xe54, 0x190799}};
    static const struct reg dsi[] = {
        {DSI + 0x134, 0x1d174},   {DSI + 0x300, 0x50},    {DSI + 0x344, 0x438},
        {DSI + 0x304, 0x48ba3},   {DSI + 0x30c, 0x91746}, {DSI + 0x314, 0x1eae8ba},
        {DSI + 0x31c, 0x1fd1746}, {DSI + 0x324, 5},       {DSI + 0x32c, 0x14},
        {DSI + 0x334, 0x780},     {DSI + 0x33c, 0xa},     {DSI + 0x20c, 2}};
    if (checks(s, pre, COUNT(pre)))
        return -1;
    wr(0xfd7c04c0, 0x187f0008);
    if ((rd(0xfd7c04c0) & 0x187f) != 8)
        return -1;
    s->video = 1;
    upd(VOP + 0x30, 0x10000000, 0x10000000);
    upd(VOP + 0x2c, 0x3000800, 0);
    upd(VOP + 0x600, 4, 0x10000000);
    upd(VOP + 0x608, 0xffff, 0x7888);
    upd(VOP + 0x6e8, 0xff000000, 0x36000000);
    writes(vop, COUNT(vop));
    wr(VOP, 0x48004);
    wr(VOP + 0xe00, 0);
    if (wait(s, VOP + 0xe00, 0x80000000, 0, 40000) || wait(s, VOP, 4, 0, 80000))
        return -1;
    for (unsigned i = 0; i < COUNT(vop); i++)
        if (rd(vop[i].a) != (i ? vop[i].v : 0))
            return -1;
    wr(VOP + 0xe00, 0x80000000);
    if (wait(s, VOP + 0xe00, 0x80000000, 0x80000000, 10000))
        return -1;
    wr(0xfd5a4000, 0x00ff0050);
    if ((rd(0xfd5a4000) & 255) != 0x50)
        return -1;
    writes(dsi, COUNT(dsi));
    upd(DSI + 0x104, 1, 0);
    wr(VOP + 0x28, 0x40);
    wr(VOP, 0x48004);
    wr(DSI + 0x18, 3);
    if (wait(s, DSI + 0x1c, 7, 3, 20000))
        return -1;
    wr(VOP + 0x78, 0x07990799);
    wr(VOP + 0xc4, 0x40004);
    wr(VOP + 0xe00, 0);
    wr(VOP, 0x48004);
    if (wait(s, VOP + 0xcc, 4, 4, 40000))
        return -1;
    wr(VOP + 0xc4, 0x40004);
    if (wait(s, VOP + 0xcc, 4, 0, 10000) || wait(s, VOP + 0xcc, 4, 4, 40000))
        return -1;
    wr(VOP + 0xe08, 3);
    if (commit(s) || (rd(VOP + 0xe08) & 3) != 3 || irq_ok(s))
        return -1;
    s->log("[mipi-c] video_start(): pass\n");
    return 0;
}
static int window_open(struct display_session *s) {
    if (rd(FW + 0xf0) != 0xffff || rd(FW) != 0xffff0000)
        return -1;
    for (unsigned i = 4; i < 0x40; i += 4)
        if (rd(FW + i))
            return -1;
    for (unsigned i = 0x40; i < 0xe8; i += 4) {
        uint32_t v = rd(FW + i);
        if ((v ^ (v >> 1)) & 0x10001)
            return -1;
    }
    s->window = 1;
    wr(FW + 4, 0x7fff0108);
    if ((rd(FW + 4) & 0x7fff7fff) != 0x7fff0108)
        return -1;
    wr(FW, 0x80ff0000);
    return ((rd(FW) & 0x7fff7fff) != 0x00ff0000 || rd(FW + 0xf0) != 0xffff) ? -1 : 0;
}
static int framebuffer_precheck(void) {
    if (rd(VOP + 0x7e04) != 0x18 || rd(VOP + 0x7f04) != 0x18)
        return -1;
    for (unsigned i = 0; i < 4; i++)
        if (rd(VOP + 0x1810 + 0x30 * i) & 1)
            return -1;
    return 0;
}
int display_get_surface(const struct display_session *s, struct fb_surface *fb) {
    if (!s || !fb || !s->ready || s->closed)
        return -1;
    *fb = (struct fb_surface){(uint32_t *)FB, FB_WIDTH, FB_HEIGHT, FB_STRIDE, FB_BYTES};
    return 0;
}
int display_flush(struct display_session *s) {
    if (!s || !s->ready || s->closed)
        return -1;
    /* 显存有效内容由上层写入；仅清零末尾预留区并同步至扫描硬件。 */
    for (uintptr_t a = FB + FB_BYTES; a < FB_END; a += 4)
        *(volatile uint32_t *)a = 0;
    uint64_t ctr;
    __asm__ volatile("mrs %0,ctr_el0" : "=r"(ctr));
    unsigned line = 4u << ((ctr >> 16) & 15);
    for (uintptr_t a = FB; a < FB_END; a += line)
        __asm__ volatile("dc cvac,%0" ::"r"(a) : "memory");
    barrier();
    s->flushed = 1;
    return 0;
}
int display_enable(struct display_session *s) {
    if (!s || !s->ready || !s->flushed || s->closed || s->enable_attempted)
        return -1;
    s->enable_attempted = 1;
    static const struct maskreg regs[] = {{0x600, 0xd0000004, 0x90000000},
                                          {0x604, ~0u, 0x76543012},
                                          {0x608, 0x300ffff, 0x2007088},
                                          {0x6e8, 0xff000000, 0x26000000},
                                          {0x6f8, 0xff, 0x17},
                                          {0xe30, ~0u, 0x241000a},
                                          {0xe08, 3, 0},
                                          {0x1800, 2, 0},
                                          {0x1804, 0x8001f1f0, 0xb0a0},
                                          {0x1808, 2, 0},
                                          {0x1810, 0x70533f, 0},
                                          {0x1830, 0x33, 0},
                                          {0x181c, ~0u, 0x438},
                                          {0x1814, ~0u, FB},
                                          {0x1820, ~0u, 0x77f0437},
                                          {0x1824, ~0u, 0x77f0437},
                                          {0x1828, ~0u, 0}};
    wr(VOP + 0xe08, 1);
    if (commit(s) || !(rd(GPIO1 + 0x70) & 0x10000))
        return -1;
    wr(GPIO1, 0x40004);
    for (unsigned i = 0; i < 40; i++)
        if (delay(50000))
            return -1;
    wr(GPIO1, 0x40000);
    upd(VOP + 8, 0x80000000, 0);
    if (rd(VOP + 8) & 0x80000000)
        return -1;
    s->irq = 1;
    wr(VOP + 0x84, 0x20002);
    wr(VOP + 0x94, 0x20002);
    wr(VOP + 0x80, 0x20002);
    wr(VOP + 0x90, 0x20002);
    wr(VOP + 0xc4, 0x100010);
    wr(VOP + 0xc0, 0x100010);
    wr(VOP + 0x600, 0x90000000);
    wr(VOP + 0x604, 0x76543012);
    upd(VOP + 0x608, 0x300ffff, 0x2007088);
    if (commit(s))
        return -1;
    for (unsigned i = 0; i < COUNT(regs); i++)
        upd(VOP + regs[i].off, regs[i].mask, regs[i].value);
    if (commit(s))
        return -1;
    for (unsigned i = 0; i < COUNT(regs); i++)
        if ((rd(VOP + regs[i].off) & regs[i].mask) != regs[i].value)
            return -1;
    if (window_open(s))
        return -1;
    wr(VOP + 0x84, 0x20002);
    wr(VOP + 0x94, 0x20002);
    wr(VOP + 0xc4, 0x100010);
    s->region = 1;
    upd(VOP + 0x1810, 1, 1);
    if (commit(s) || !(rd(VOP + 0x1810) & 1) || !(rd(GPIO1 + 0x70) & 0x10000))
        return -1;
    wr(GPIO1, 0x40004);
    if (delay(50000))
        return -1;
    wr(VOP + 0xc4, 0x100010);
    s->active = 1;
    return 0;
}
int display_monitor(struct display_session *s, unsigned intervals) {
    if (!s || !s->active || s->closed || intervals > 120u)
        return -1;
    for (unsigned i = 0; i < intervals; i++)
        if (delay(50000) || (rd(VOP + 0x88) & 2) || (rd(VOP + 0x98) & 2) ||
            ((rd(VOP + 0x7e04) | rd(VOP + 0x7f04)) & 7) || irq_ok(s))
            return -1;
    return 0;
}
int display_shutdown(struct display_session *s) {
    if (!s || !s->started || s->closed)
        return -1;
    s->closed = 1;
    s->active = 0;
    int bad = 0, cmd = 0;
    if (s->panel)
        wr(GPIO1, 0x40000);
    if (s->irq) {
        wr(VOP + 0x80, 0x20000);
        wr(VOP + 0x90, 0x20000);
        wr(VOP + 0xc0, 0x100000);
    }
    if (s->region) {
        upd(VOP + 0x1810, 1, 0);
        if (commit(s) || (rd(VOP + 0x1810) & 1) || delay(40000))
            bad = 1;
        else
            s->region = 0;
    }
    if (s->video) {
        wr(DSI + 0x344, 0);
        wr(DSI + 0x18, 2);
        cmd = !wait(s, DSI + 0x1c, 7, 2, 80000);
        if (!cmd)
            bad = 1;
        upd(VOP + 0xe00, 0x80000000, 0x80000000);
        wr(VOP, 0x48004);
        if (delay(20000))
            bad = 1;
        wr(VOP + 0x28, 0);
        wr(VOP + 0xe08, 0);
        wr(VOP, 0x48004);
        if (rd(VOP + 0x1810) & 1)
            bad = 1;
        else if (!bad)
            s->region = 0;
    } else if (s->host)
        cmd = (rd(DSI + 0x1c) & 7) == 2;
    /* Never close the DMA aperture while region disable is unconfirmed. */
    if (s->window && !s->region && !wait(s, VOP + 0x7e04, 0x1f, 0x18, 10000) &&
        !wait(s, VOP + 0x7f04, 0x1f, 0x18, 10000)) {
        wr(FW, 0xffff0000);
        if (rd(FW) != 0xffff0000)
            bad = 1;
        else {
            wr(FW + 4, 0);
            if (rd(FW + 4))
                bad = 1;
        }
    } else if (s->window)
        bad = 1;
    if (s->host && cmd && s->panel_ready) {
        wr(DSI + 0x20c, 0x100000);
        upd(DSI + 0x104, 1, 1);
        if (packets(s, ebf410125_exit_sequence, sizeof(ebf410125_exit_sequence)))
            bad = 1;
    }
    if (s->host) {
        wr(DSI + 0xc, 0);
        if (rd(DSI + 0xc) & 1)
            bad = 1;
        wr(DSI + 0x10, 0);
    }
    if (s->phy) {
        for (unsigned i = 0; i < 5; i++)
            upd(PHY + 0x300 + 0x100 * i, 1, 0);
        wr(0xfd7f0a10, 0x80008);
        upd(PHY + 0x100, 0x1000, 0);
        if (!(rd(0xfd7f0a10) & 8) || (rd(PHY + 0x100) & 0x1000))
            bad = 1;
        for (unsigned i = 0; i < 5; i++)
            if (rd(PHY + 0x300 + 0x100 * i) & 1)
                bad = 1;
    }
    if (s->panel) {
        wr(GPIO0, 0x80000000);
        wr(GPIO1 + 4, 0x10000);
        if ((rd(GPIO0 + 0x70) & 0x8000) || (rd(GPIO1 + 0x70) & 0x10004))
            bad = 1;
    }
    s->log(bad ? "[mipi-c] cleanup failed; power cycle required\n"
               : "[mipi-c] cleanup pass; cold boot before next run\n");
    return bad ? -1 : 0;
}
int display_init(struct display_session *s, void (*log)(const char *)) {
    uint64_t el, sctlr, hz;
    if (!s || s->started || !log)
        return -1;
    __asm__ volatile("mrs %0,CurrentEL" : "=r"(el));
    if (el != 12)
        return -1;
    __asm__ volatile("mrs %0,sctlr_el3" : "=r"(sctlr));
    __asm__ volatile("mrs %0,cntfrq_el0" : "=r"(hz));
    if ((sctlr & 0x1005) || hz != 24000000 || delay(10))
        return -1;
    s->log = log;
    s->started = 1;
    if (power_and_clocks(s) || panel_gpio(s) || host_phy(s) ||
        packets(s, ebf410125_init_sequence, sizeof(ebf410125_init_sequence)) || delay(35000) ||
        panel_read(s) || video_start(s) || framebuffer_precheck())
        return -1;
    s->ready = 1;
    return 0;
}

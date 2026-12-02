/* 自研 DDR 后的 CODE472：DWC3 DDR DMA 事件环验证。
 * 只测试 RAM 与 USB device core，不访问任何存储控制器。
 * 不实现 EP0；主机枚举失败是本阶段的预期行为。
 */
#include <stdint.h>
#define USB 0xfc000000UL
#define UART 0xfeb50000UL
#define RING 0x02002000UL
#define DCTL 0xc704
#define DSTS 0xc70c
#define CNT 0xc40c
#define RUN (1u << 31)
#define RESET (1u << 30)
#define HALT (1u << 22)
#define MARK 0xa5a5a5a5u

/* CODE472 独立入口，使用已在 DDR V6 验证的栈顶。 */
__asm__(".pushsection .text.entry,\"ax\",%progbits\n"
        ".global _start\n_start:\n"
        "msr daifset,#0xf\n"
        "mrs x0,CurrentEL\ncmp x0,#12\nb.ne 2f\n"
        "mrs x0,sctlr_el3\ntst x0,#1\nb.ne 2f\n"
        "tst x0,#4\nb.ne 2f\n"
        "adr x0,_start\nadr x2,__image_end\n"
        "movz x1,#0x0200,lsl #16\nmovk x1,#0x2140\n"
        "cmp x0,x1\nb.hs 3f\n"
        "movk x1,#0x1fc0\ncmp x2,x1\nb.hi 2f\n"
        "3: movz x1,#0x0400,lsl #16\nmovk x1,#0x1000\n"
        "cmp x0,x1\nb.hs 1f\n"
        "movk x1,#0x0000\ncmp x2,x1\nb.hi 2f\n"
        "1: msr spsel,#1\n"
        "movz x0,#0x0400,lsl #16\nmovk x0,#0x1000\nmov sp,x0\n"
        "bl usb_main\n"
        "2: wfe\nb 2b\n.popsection\n");

static inline void barrier(void) {
    __asm__ volatile("dsb sy" ::: "memory");
}
static uint32_t rd(unsigned off) {
    return *(volatile uint32_t *)(USB + off);
}
static void wr(unsigned off, uint32_t v) {
    *(volatile uint32_t *)(USB + off) = v;
    barrier();
}
static uint64_t ticks(void) {
    uint64_t v;
    __asm__ volatile("isb; mrs %0,cntpct_el0" : "=r"(v));
    return v;
}
static void put(char c) {
    for (unsigned i = 0; i < 100000; ++i) {
        if (*(volatile uint32_t *)(UART + 0x14) & 32) {
            *(volatile uint32_t *)UART = (unsigned char)c;
            return;
        }
    }
}
static void msg(const char *s) {
    while (*s) {
        if (*s == '\n') put('\r');
        put(*s++);
    }
}
static void val(const char *s, uint64_t v) {
    msg(s);
    for (int i = 60; i >= 0; i -= 4)
        put("0123456789abcdef"[(v >> i) & 15]);
    msg("\n");
}
static int wait(unsigned off, uint32_t mask, uint32_t want, unsigned ms) {
    uint64_t t = ticks();
    for (unsigned i = 0; i < 20000000u; ++i) {
        if ((rd(off) & mask) == want) return 1;
        if (ticks() - t >= (uint64_t)ms * 24000) break;
    }
    val("TIMEOUT REG ", off);
    val("TIMEOUT VAL ", rd(off));
    return 0;
}
static void delay(unsigned ms) {
    uint64_t t = ticks();
    for (unsigned i = 0; i < 20000000u; ++i)
        if (ticks() - t >= (uint64_t)ms * 24000) break;
}
static void snapshot(void) {
    val("DCTL ", rd(DCTL));
    val("DSTS ", rd(DSTS));
    val("GEVNTADRLO ", rd(0xc400));
    val("GEVNTADRHI ", rd(0xc404));
    val("GEVNTSIZ ", rd(0xc408));
    val("GEVNTCOUNT ", rd(CNT));
}
static int halt_device(void) {
    wr(DCTL, rd(DCTL) & ~(RUN | RESET | (1u << 19)));
    uint64_t t = ticks();
    for (unsigned i = 0; i < 20000000u; ++i) {
        if (rd(DSTS) & HALT) return 1;
        unsigned n = rd(CNT) & 0xfffcu;
        if (n && n <= 256) wr(CNT, n);
        if (ticks() - t >= 12000000u) break;
    }
    return 0;
}
static int reset_device(void) {
    wr(DCTL, RESET);
    return wait(DCTL, RESET, 0, 500) && wait(DSTS, HALT, HALT, 500);
}
void usb_main(void) {
    volatile uint32_t *ring = (volatile uint32_t *)RING;
    uint64_t hz, pc;
    __asm__ volatile("mrs %0,cntfrq_el0" : "=r"(hz));
    __asm__ volatile("adr %0,_start" : "=r"(pc));
    msg("\nSELF USBPLUG DDR DMA V2\n");
    val("CODE472 BASE ", pc);
    val("CNTFRQ BEFORE ", hz);
    val("GSNPSID ", rd(0xc120));
    if (rd(0xc120) != 0x5533300au) {
        msg("USB ID GUARD FAIL\n");
        return;
    }
    /* BootROM 交接后可能清除 CNTFRQ_EL0；先恢复频率，不重置运行中的计数器。 */
    hz = 24000000u;
    __asm__ volatile("msr cntfrq_el0,%0; isb" :: "r"(hz) : "memory");
    __asm__ volatile("mrs %0,cntfrq_el0" : "=r"(hz));
    val("CNTFRQ AFTER ", hz);
    if (hz != 24000000u) {
        msg("CNTFRQ WRITE FAIL\n");
        return;
    }
    uint64_t t = ticks();
    for (unsigned i = 0; i < 10000u && ticks() == t; ++i) {}
    if (ticks() == t) {
        /* 复用已通过的 DDR CODE471 系统计数器启动序列。 */
        msg("COUNTER STOPPED; INIT\n");
        static const unsigned off[] = {4, 0x14, 0x18, 8, 4};
        static const uint32_t v[] = {0, ~0u, ~0u, 0, 1};
        for (unsigned i = 0; i < 5; ++i) {
            *(volatile uint32_t *)(0xfd8c8000UL + off[i]) = v[i];
            barrier();
        }
        t = ticks();
        for (unsigned i = 0; i < 10000u && ticks() == t; ++i) {}
        if (ticks() == t) {
            msg("TIMER FAIL\n");
            return;
        }
    }
    msg("CODE472 TIMER PASS\n");
    snapshot();
    if (halt_device()) {
        msg("OLD HALT PASS\n");
        delay(300);
    } else {
        msg("OLD HALT TIMEOUT; DEVICE RESET\n");
    }
    if (!reset_device()) {
        msg("RESET FAIL; POWER CYCLE\n");
        return;
    }
    msg("RESET HALT PASS\n");
    delay(300);
    wr(0xc110, (rd(0xc110) & ~((3u << 12) | (1u << 11))) | (2u << 12));
    wr(0xc200, rd(0xc200) & ~((1u << 6) | (1u << 31)));
    wr(0xc700, rd(0xc700) & ~((127u << 3) | 7u | (1u << 22)));
    wr(0xc720, 0);
    unsigned pending = rd(CNT) & 0xfffcu;
    if (pending > 256) {
        msg("OLD COUNT INVALID\n");
        return;
    }
    if (pending) wr(CNT, pending);
    if (rd(CNT) & 0xfffcu) {
        msg("OLD COUNT NOT ZERO\n");
        return;
    }
    for (int i = -16; i < 80; ++i) ring[i] = MARK;
    barrier();
    for (int i = -16; i < 80; ++i) {
        if (ring[i] != MARK) {
            msg("DDR RING CPU TEST FAIL\n");
            return;
        }
    }
    msg("DDR RING CPU TEST PASS\n");
    wr(0xc400, RING);
    wr(0xc404, 0);
    wr(0xc408, 0x80000100u);
    wr(0xc708, 7);
    if (rd(0xc400) != RING || rd(0xc404) || (rd(0xc408) & 0xffffu) != 256u) {
        msg("RING REG READBACK FAIL\n");
        return;
    }
    msg("DDR RING REG PASS\n");
    wr(DCTL, rd(DCTL) | RUN);
    msg("USB RUN; WAIT DEVICE EVENT\n");
    t = ticks();
    unsigned n = 0;
    for (unsigned i = 0; i < 100000000u; ++i) {
        n = rd(CNT) & 0xfffcu;
        if (n || ticks() - t >= 120000000u) break;
    }
    barrier();
    val("EVENT COUNT ", n);
    uint32_t first = ring[0];
    val("EVENT WORD0 ", first);
    unsigned valid = n >= 4 && n <= 256 && first != MARK && (first & 1u);
    /* 首先记录证据，再停止控制器；绝不在活动 DMA 时重用缓冲区。 */
    if (!halt_device()) {
        msg("FINAL HALT TIMEOUT; RESET\n");
        if (!reset_device()) {
            msg("FINAL RESET FAIL; POWER CYCLE\n");
            return;
        }
    }
    msg("FINAL HALT PASS\n");
    barrier();
    unsigned guard = 1;
    for (int i = -16; i < 0; ++i) if (ring[i] != MARK) guard = 0;
    for (int i = 64; i < 80; ++i) if (ring[i] != MARK) guard = 0;
    msg(guard ? "DDR DMA GUARD PASS\n" : "DDR DMA GUARD FAIL\n");
    msg(valid && guard ? "DDR USB DMA EVENT PASS\n" : "DDR USB DMA EVENT NOT PROVEN\n");
    snapshot();
    msg("RAM ONLY; POWER CYCLE REQUIRED\n");
}

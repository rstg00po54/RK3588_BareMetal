/* 自研 DDR 后的 CODE472：DWC3 DDR DMA 事件环验证。
 * 只测试 RAM 与 USB device core，不访问任何存储控制器。
 * V5：RockUSB CBW/CSW 协议诊断，仅允许 TD、RCB，不访问存储。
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
        "movz x1,#0x0200,lsl #16\nmovk x1,#0x3100\n"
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

/* 保留 V2 的事件环，独立的固定 DDR TRB、SETUP、DATA 和状态区域。 */
#define ring4 ((volatile uint32_t *)RING)
#define trb4 ((volatile uint32_t *)0x02002200UL)
#define setup4 ((volatile unsigned char *)0x02002240UL)
#define data4 ((volatile unsigned char *)0x02002280UL)
struct epstate {
    unsigned cursor, phase, config, reported, status_ep, three;
    unsigned setups, resets, connects, stalls;
    unsigned speed, bulk_phase, rounds;
    uint32_t tag, residue;
    unsigned in_len, csw_status;
};
#define S (*(volatile struct epstate *)0x02002300UL)
#define cursor4 S.cursor
#define phase4 S.phase
#define config4 S.config
#define config_reported S.reported
#define status_ep4 S.status_ep
#define three4 S.three
#define setups4 S.setups
#define resets4 S.resets
#define connects4 S.connects
#define stalls4 S.stalls
static int cmd4(unsigned ep, unsigned cmd, uint32_t p0, uint32_t p1, uint32_t p2) {
    unsigned b = 0xc800 + ep * 16;
    if (!wait(b + 12, 1 << 10, 0, 50))
        return 0;
    wr(b, p2);
    wr(b + 4, p1);
    wr(b + 8, p0);
    wr(b + 12, cmd | (1 << 10));
    if (!wait(b + 12, 1 << 10, 0, 50))
        return 0;
    if (rd(b + 12) & 0xf000) {
        val("EP CMD ERROR ", rd(b + 12));
        return 0;
    }
    return 1;
}

static int xfer4(unsigned ep, volatile unsigned char *buf, unsigned len, unsigned type) {
    uint64_t a = (uintptr_t)buf, t = (uintptr_t)trb4;
    trb4[0] = (uint32_t)a;
    trb4[1] = (uint32_t)(a >> 32);
    trb4[2] = len;
    trb4[3] = (type << 4) | (1 << 11) | (1 << 10) | 3;
    __asm__ volatile("dsb sy" ::: "memory");
    return cmd4(ep, 6, (uint32_t)(t >> 32), (uint32_t)t, 0);
}

/* EP1 OUT/IN 对应物理端点 2/3；各有独立 TRB 和缓冲区。 */
#define BULK_LEN 512u
#define BULK_OUT ((volatile uint32_t *)0x02002800UL)
#define BULK_IN ((volatile uint32_t *)0x02002c00UL)
#define OUT_TRB ((volatile uint32_t *)0x02002400UL)
#define IN_TRB ((volatile uint32_t *)0x02002440UL)
static int bulk_guards(void) {
    for (unsigned j = 0; j < 16; ++j) {
        if (((volatile uint32_t *)0x020027c0UL)[j] != MARK ||
            ((volatile uint32_t *)0x02002a00UL)[j] != MARK ||
            ((volatile uint32_t *)0x02002bc0UL)[j] != MARK ||
            ((volatile uint32_t *)0x02002e00UL)[j] != MARK) return 0;
    }
    return 1;
}
static int bulk_xfer(unsigned ep, unsigned len) {
    volatile uint32_t *trb = ep == 2 ? OUT_TRB : IN_TRB;
    uintptr_t a = (uintptr_t)(ep == 2 ? BULK_OUT : BULK_IN);
    uintptr_t t = (uintptr_t)trb;
    trb[0] = (uint32_t)a;
    trb[1] = (uint32_t)(a >> 32);
    trb[2] = len;
    trb[3] = (1u << 4) | (1u << 11) | (1u << 10) | 3u;
    barrier();
    return cmd4(ep, 6, (uint32_t)(t >> 32), (uint32_t)t, 0);
}
static int bulk_start(void) {
    unsigned mps = S.speed == 0 ? 512 : 64;
    uint32_t fifo = rd(0xc304);
    val("TX FIFO1 ", fifo);
    if (!(fifo & 0xffffu)) {
        msg("BULK FIFO1 EMPTY\n");
        return 0;
    }
    for (unsigned ep = 2; ep <= 3; ++ep) {
        unsigned p0 = (2u << 1) | (mps << 3) | (ep == 3 ? (1u << 17) : 0);
        unsigned p1 = (ep << 25) | (1u << 8) | (1u << 10);
        if (!cmd4(ep, 1, p0, p1, 0)) {
            val("BULK CONFIG FAIL EP ", ep);
            return 0;
        }
    }
    wr(0xc720, 15);
    S.bulk_phase = 1;
    if (!bulk_xfer(2, BULK_LEN)) return 0;
    msg("ROCKUSB CBW READY\n");
    return 1;
}
/* USB BOT 的 CBW=31 字节、CSW=13 字节，均为小端字段。
 * OUT TRB 按最大包长提交，短包完成后从残余长度计算真实长度。
 * V5 不声明任何存储能力，也不伪造芯片/Flash 信息。 */
static volatile unsigned char *rock_in(void) { return (volatile unsigned char *)BULK_IN; }
static uint32_t get_le(const volatile unsigned char *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void put_le(volatile unsigned char *p, uint32_t v) {
    for (unsigned i = 0; i < 4; ++i) p[i] = (unsigned char)(v >> (8 * i));
}
static int rock_csw(void) {
    volatile unsigned char *p = rock_in();
    put_le(p, 0x53425355u);
    put_le(p + 4, S.tag);
    put_le(p + 8, S.residue);
    p[12] = (unsigned char)S.csw_status;
    S.bulk_phase = 3;
    S.in_len = 13;
    return bulk_xfer(3, 13);
}
static int rock_cbw(unsigned actual) {
    volatile const unsigned char *p = (volatile const unsigned char *)BULK_OUT;
    if (actual != 31 || get_le(p) != 0x43425355u || p[13] ||
        !p[14] || p[14] > 16 || (p[12] & 0x7f)) {
        val("INVALID CBW LEN ", actual);
        return 0;
    }
    S.tag = get_le(p + 4);
    S.residue = get_le(p + 8);
    S.csw_status = 1;
    unsigned op = p[15];
    val("ROCKUSB OP ", op);
    val("ROCKUSB TAG ", S.tag);
    val("ROCKUSB LENGTH ", S.residue);
    if (op == 0 && S.residue == 0 && p[14] == 6 && p[12] == 0x80) {
        S.csw_status = 0;
        return rock_csw();
    }
    if (op == 0xaa && S.residue == 8 && p[14] == 6 && p[12] == 0x80) {
        volatile unsigned char *out = rock_in();
        for (unsigned i = 0; i < 8; ++i) out[i] = 0;
        S.residue = 0;
        S.csw_status = 0;
        S.bulk_phase = 2;
        S.in_len = 8;
        return bulk_xfer(3, 8);
    }
    /* 无数据的未知命令返回失败；有数据的未知命令终止连接，
     * 不把 CSW 当成数据，不接收写入 payload，不操作存储。 */
    msg("ROCKUSB UNSUPPORTED; NO STORAGE ACCESS\n");
    if (!S.residue) return rock_csw();
    return 0;
}
static int bulk_event(unsigned ep, unsigned type, unsigned st, uint32_t e) {
    if (!S.bulk_phase || !config4) return 0;
    if (type != 1) return 1;
    volatile uint32_t *trb = ep == 2 ? OUT_TRB : IN_TRB;
    barrier();
    unsigned remain = trb[2] & 0xffffffu;
    if ((st & 1) || (trb[3] & 1) || !bulk_guards()) {
        val("ROCKUSB FAIL EVENT ", e);
        val("ROCKUSB TRB SIZE ", trb[2]);
        val("ROCKUSB TRB CTRL ", trb[3]);
        return 0;
    }
    if (ep == 2 && S.bulk_phase == 1 && remain <= BULK_LEN)
        return rock_cbw(BULK_LEN - remain);
    if (ep == 3 && !remain) {
        if (S.bulk_phase == 2) return rock_csw();
        if (S.bulk_phase == 3) {
            ++S.rounds;
            val("ROCKUSB CSW COMPLETE ", S.rounds);
            S.bulk_phase = 1;
            return bulk_xfer(2, BULK_LEN);
        }
    }
    val("ROCKUSB PHASE FAIL EVENT ", e);
    return 0;
}

static int arm4(void) {
    phase4 = 1;
    return xfer4(0, setup4, 8, 2);
}

static int status4(unsigned ep) {
    phase4 = 4;
    return xfer4(ep, setup4, 0, three4 ? 4 : 3);
}

static int reject4(void) {
    return cmd4(0, 4, 0, 0, 0) && arm4();
}

static const unsigned char dev4[] = {18, 1, 1, 2, 0, 0, 0, 64, 0x07, 0x22, 0x0b, 0x35, 0, 5, 0, 0, 0, 1};
static const unsigned char cfg4[] = {
    9, 2, 32, 0, 1, 1, 0, 0x80, 50,
    9, 4, 0, 0, 2, 0xff, 6, 5, 0,
    7, 5, 0x01, 2, 0, 2, 0,
    7, 5, 0x81, 2, 0, 2, 0
};
static const unsigned char cfgfs[] = {
    9, 2, 32, 0, 1, 1, 0, 0x80, 50,
    9, 4, 0, 0, 2, 0xff, 6, 5, 0,
    7, 5, 0x01, 2, 64, 0, 0,
    7, 5, 0x81, 2, 64, 0, 0
};
static const unsigned char qual4[] = {10, 6, 1, 2, 0, 0, 0, 64, 1, 0};
/* bcdUSB=0x0201 是 rkdeveloptool 的 Loader 识别约定。
 * BOS 含 USB 2.0 Extension，不宣告尚未实现的 LPM 或 SuperSpeed。
 * 总长 12 字节；reply4 按 wLength 截断，兼容先读 5 字节头部。 */
static const unsigned char bos4[] = {
    5, 0x0f, 12, 0, 1,
    7, 0x10, 2, 0, 0, 0, 0
};
static int reply4(const unsigned char *p, unsigned n, unsigned len, unsigned other) {
    if (n > len)
        n = len;
    for (unsigned i = 0; i < n; ++i)
        data4[i] = p[i];
    if (other && n > 1)
        data4[1] = 7;
    phase4 = 2;
    status_ep4 = 0;
    three4 = 1;
    return xfer4(1, data4, n, 5);
}

static int handle4(void) {
    unsigned bm = setup4[0], req = setup4[1], v = setup4[2] | (setup4[3] << 8),
             idx = setup4[4] | (setup4[5] << 8), len = setup4[6] | (setup4[7] << 8);
    ++setups4;
    if (bm == 0xc0 && req == 0x51 && !v && !idx && len && config4) {
        static const unsigned char pong[] = {'D','D','R','U','S','B','V','5'};
        return reply4(pong, sizeof(pong), len, 0);
    }
    if (setups4 <= 16)
        val("SETUP ", ((uint64_t)bm << 56) | ((uint64_t)req << 48) |
            ((uint64_t)v << 32) | ((uint64_t)idx << 16) | len);
    if (bm == 0x80 && req == 6 && (v & 255) == 0 && idx == 0 && len) {
        switch (v >> 8) {
            case 1:
                return reply4(dev4, sizeof(dev4), len, 0);
            case 2:
                return reply4(S.speed == 0 ? cfg4 : cfgfs, sizeof(cfg4), len, 0);
            case 6:
                return reply4(qual4, sizeof(qual4), len, 0);
            case 7:
                return reply4(S.speed == 0 ? cfgfs : cfg4, sizeof(cfg4), len, 1);
            case 0x0f:
                val("BOS REPLY LENGTH ", len < sizeof(bos4) ? len : sizeof(bos4));
                return reply4(bos4, sizeof(bos4), len, 0);
        }
    }
    if (bm == 0 && req == 5 && v <= 127 && !idx && !len && !config4) {
        wr(0xc700, (rd(0xc700) & ~(127U << 3)) | (v << 3));
        phase4 = 3;
        status_ep4 = 1;
        three4 = 0;
        return 1;
    }
    if (bm == 0 && req == 9 && v <= 1 && !idx && !len) {
        /* V5 不回收活动 Bulk TRB；解除配置须冷启动。 */
        if (S.bulk_phase && v != config4) return 0;
        config4 = v;
        if (!S.bulk_phase) config_reported = 0;
        phase4 = 3;
        status_ep4 = 1;
        three4 = 0;
        return 1;
    }
    if (bm == 0x80 && req == 8 && !v && !idx && len == 1) {
        unsigned char b = (unsigned char)config4;
        return reply4(&b, 1, len, 0);
    }
    if ((bm == 0x80 || bm == 0x81 || bm == 0x82) && req == 0 && !v && len == 2 &&
        (idx == 0 || (bm == 0x82 && (idx == 0x80 || (config4 && (idx == 1 || idx == 0x81)))))) {
        unsigned char b[2] = {0, 0};
        return reply4(b, 2, len, 0);
    }
    if (bm == 0x81 && req == 10 && !v && !idx && len == 1 && config4) {
        unsigned char b = 0;
        return reply4(&b, 1, len, 0);
    }
    if (bm == 1 && req == 11 && !v && !idx && !len && config4) {
        phase4 = 3;
        status_ep4 = 1;
        three4 = 0;
        return 1;
    }
    ++stalls4;
    if (stalls4 <= 8) val("STALL REQ ", ((uint64_t)bm << 8) | req);
    return reject4();
}

static int poll_ep(void) {
    unsigned count = rd(CNT) & 0xfffcu;
    if (count > 256) {
        val("EVENT OVERFLOW ", count);
        return 0;
    }
    for (unsigned i = 0; i < count / 4; ++i) {
        barrier();
        uint32_t e = ring4[cursor4];
        cursor4 = (cursor4 + 1) & 63;
        wr(CNT, 4);
        int ok = 1;
        if (e & 1) {
            if (e & 0xfe) return 0;
            unsigned type = (e >> 8) & 15;
            if (type == 1) {
                ++resets4;
                config_reported = config4 = 0;
                wr(0xc700, rd(0xc700) & ~(127u << 3));
                msg("USB BUS RESET\n");
                if (phase4 != 1 || S.bulk_phase) ok = 0;
            } else if (type == 2) {
                ++connects4;
                unsigned speed = rd(DSTS) & 7;
                S.speed = speed;
                val("USB CONNECT SPEED ", speed);
                if (speed > 1) ok = 0;
            } else if (type == 0) {
                config_reported = config4 = 0;
                msg("USB DISCONNECT\n");
                if (phase4 != 1 || S.bulk_phase) ok = 0;
            } else if (type == 9 || type == 11) {
                ok = 0;
            }
        } else {
            unsigned ep = (e >> 1) & 31, type = (e >> 6) & 15, st = (e >> 12) & 15;
            if (ep > 1) {
                if (ep > 3 || !bulk_event(ep, type, st, e)) return 0;
                continue;
            }
            if (type == 1) {
                if ((st & 1) || (trb4[3] & 1)) ok = 0;
                else if (phase4 == 1 && ep == 0)
                    ok = !(trb4[2] & 0xffffff) && handle4();
                else if (phase4 == 2 && ep == 1)
                    phase4 = 3;
                else if (phase4 == 4 && ep == status_ep4) {
                    if (config4 && !config_reported) {
                        config_reported = 1;
                        msg("DDR USB EP0 CONFIGURED PASS\n");
                        if (!bulk_start()) return 0;
                    }
                    ok = arm4();
                } else ok = 0;
            } else if (type == 3 && (st & 3) == 2 && phase4 == 3 && ep == status_ep4)
                ok = status4(ep);
        }
        if (!ok) {
            val("EP0 FAIL EVENT ", e);
            val("PHASE ", phase4);
            val("TRB SIZE ", trb4[2]);
            val("TRB CTRL ", trb4[3]);
            return 0;
        }
    }
    return 1;
}
void usb_main(void) {
    volatile uint32_t *ring = (volatile uint32_t *)RING;
    uint64_t hz, pc;
    __asm__ volatile("mrs %0,cntfrq_el0" : "=r"(hz));
    __asm__ volatile("adr %0,_start" : "=r"(pc));
    msg("\nSELF USBPLUG ROCKUSB V5.1\n");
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
    /* 在控制器仍停止时初始化 DMA 工作区。 */
    for (unsigned i = 0; i < 0xf00 / 4; ++i)
        ((volatile uint32_t *)0x02002200UL)[i] = 0;
    for (unsigned j = 0; j < 16; ++j) {
        ((volatile uint32_t *)0x020027c0UL)[j] = MARK;
        ((volatile uint32_t *)0x02002a00UL)[j] = MARK;
        ((volatile uint32_t *)0x02002bc0UL)[j] = MARK;
        ((volatile uint32_t *)0x02002e00UL)[j] = MARK;
    }
    barrier();
    if (!cmd4(0, 9, 0, 0, 0)) goto fail;
    for (unsigned ep = 0; ep < 2; ++ep) {
        if (!cmd4(ep, 1, 64 << 3, (ep << 25) | (1 << 8) | (1 << 10), 0) ||
            !cmd4(ep, 2, 1, 0, 0)) goto fail;
    }
    for (unsigned ep = 2; ep <= 3; ++ep)
        if (!cmd4(ep, 2, 1, 0, 0)) goto fail;
    wr(0xc720, 3);
    if (!arm4()) goto fail;
    msg("DDR EP0 TRB ARMED\n");
    wr(DCTL, rd(DCTL) | RUN);
    msg("USB RUN; ROCKUSB VID:PID 2207:350b\n");
    while (poll_ep()) {}
fail:
    if (!halt_device() && !reset_device()) msg("FINAL HALT FAILED\n");
    else msg("FINAL HALT PASS\n");
    snapshot();
    val("ROCKUSB ROUNDS ", S.rounds);
    msg("RAM ONLY; POWER CYCLE REQUIRED\n");
}

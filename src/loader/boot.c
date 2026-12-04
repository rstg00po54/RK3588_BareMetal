#include <stdint.h>
#include "vendor1848_main.h"
#include "vendor1848_tempmap.h"
#include "access.h"
extern int probe32(uint64_t, uint32_t *), probe_store32(uint64_t, uint32_t);
#define UART 0xfeb50000ull
#define WS ((uint64_t)(uintptr_t)workspace)
#define H (WS + SRAM_H_OFF)
#define B (WS + SRAM_R_OFF)
#define POLLS 100000u
static unsigned char workspace[SRAM_WORK_SIZE] __attribute__((aligned(16)));
static struct vendor1848_main_result result;
static uint64_t last_a;
static uint32_t last_v;
#ifndef DDR_COMPACT
static uint32_t reads, writes;
static unsigned stage, channel, sub;
#endif
static unsigned approved, pending, reporting;
static uint32_t dsu_saved[4];
static dfs_native native;
#ifdef DDR_ENTRY_ABI
uint64_t boot_entry_state[9];
#endif
static void put(char c) {
    uint32_t v;
    for (unsigned i = 0; i < 100000; i++) {
        if (!probe32(UART + 0x14, &v))
            return;
        if (v & 32) {
            (void)probe_store32(UART, (unsigned char)c);
            return;
        }
    }
}
static void msg(const char *s) {
    while (*s) {
        if (*s == '\n')
            put('\r');
        char c = *s++;
#if defined(DDR_RETURN_ROM) && !defined(DDR_VERBOSE)
        if (c >= 'A' && c <= 'Z')
            c = (char)(c + ('a' - 'A'));
#endif
        put(c);
    }
}
static void val(const char *s, uint64_t v) {
    msg(s);
    for (int i = 60; i >= 0; i -= 4)
        put("0123456789abcdef"[(v >> i) & 15]);
    msg("\n");
}
/* Keep historical log output without scattering build conditions in boot_main. */
#if defined(DDR_RETURN_ROM) && !defined(DDR_VERBOSE)
#define boot_trace(s) msg(s)
static void boot_log_start(void) {
    msg("ddr1848 gcc direct v6\n");
    msg("timer(): 24 mhz\n");
}
static void boot_log_trained(void) {
    msg("vendor1848_prefix(): pass\nvendor1848_vref_gates(): pass\n"
        "vendor1848_50bc(): pass\nvendor1848_walk(): pass\n"
        "vendor1848_late_channel(): pass\n");
    val("trained channels ", result.trained);
    msg("main_map_lp4_native(): pass\n");
}
#else
#define boot_trace(s) ((void)0)
static void boot_log_start(void) {
    msg("DDR1848 GCC DIRECT V6\n");
}
static void boot_log_trained(void) {
    msg("BB34 MAP PASS\n");
}
#endif

static _Noreturn void halt(void) {
    for (;;)
        __asm__ volatile("wfe");
}
static int restore(void) {
    for (unsigned j = 0; j < 4; j++)
        if (pending & (1u << j)) {
            uint32_t x;
            uint64_t a = 0xfe0100f0ull + 4 * j;
            if (probe_store32(a, dsu_saved[j]) && probe32(a, &x) && x == dsu_saved[j])
                pending &= ~(1u << j);
        }
    return pending ? -1 : 0;
}
static _Noreturn void stop(const char *why, int rc) {
    msg(why);
    msg("\n");
    val("rc ", (uint32_t)rc);
    val("stage ", result.stage);
#ifndef DDR_COMPACT
    val("last ch ", channel);
    val("last sub ", sub);
#endif
    val("prefix ", result.prefix.stage);
    val("first ", result.prefix.cold.first.stage);
    val("second ", result.prefix.cold.second.stage);
    val("tempmap ", result.tempmap.stage);
    val("channel ", result.ch);
    if (result.ch < 4)
        val("late ", result.late[result.ch].stage);
    val("helper ", native.last_failed);
    val("address ", last_a);
    val("value ", last_v);
#ifndef DDR_COMPACT
    val("reads ", reads);
    val("writes ", writes);
#endif
    if (restore())
        msg("DSU RESTORE FAIL\n");
    msg("POWER CYCLE REQUIRED\n");
    halt();
}
void boot_fatal(uint64_t e, uint64_t l, uint64_t f) {
    if (!reporting++) {
        msg("FATAL EL3\n");
        val("ESR ", e);
        val("ELR ", l);
        val("FAR ", f);
        val("address ", last_a);
    }
    halt();
}
static uint32_t raw_read(uint64_t a) {
    uint32_t v;
    last_a = a;
    if (!probe32(a, &v))
        stop("READ ABORT", -1);
    last_v = v;
    return v;
}
static void raw_write(uint64_t a, uint32_t v) {
    last_a = a;
    last_v = v;
    if (!probe_store32(a, v))
        stop("WRITE ABORT", -1);
}
#ifndef DDR_COMPACT
static void progress(void) {
    unsigned s = result.stage, c = result.ch, p = 0;
    if (s == V1848_MAIN_PREFIX)
        p = result.prefix.stage;
    else if (s == V1848_MAIN_TEMPMAP)
        p = result.tempmap.stage;
    else if (s == V1848_MAIN_LATE && c < 4)
        p = result.late[c].stage;
    if (s != stage || c != channel || p != sub) {
        stage = s;
        channel = c;
        sub = p;
#if !defined(DDR_RETURN_ROM) || defined(DDR_VERBOSE)
        val("STAGE ", s);
        val("CH ", c);
        val("SUB ", p);
#endif
    }
}
#endif
static int in_ws(uint64_t a) {
    return !(a & 3) && a >= WS && a - WS <= sizeof workspace - 4;
}
static uint32_t rd(void *x, uint64_t a) {
    (void)x;
    if (in_ws(a))
        return *(volatile uint32_t *)(uintptr_t)a;
#ifndef DDR_COMPACT
    progress();
#endif
    last_a = a;
    if (!vendor1848_mmio_allowed(a, 0))
        stop("DENIED READ", -1);
#ifndef DDR_COMPACT
    reads++;
#endif
    return raw_read(a);
}
static void wr(void *x, uint64_t a, uint32_t v) {
    (void)x;
    if (in_ws(a)) {
        *(volatile uint32_t *)(uintptr_t)a = v;
        return;
    }
#ifndef DDR_COMPACT
    progress();
#endif
    last_a = a;
    last_v = v;
    if (!vendor1848_mmio_allowed(a, 1))
        stop("DENIED WRITE", -1);
#ifndef DDR_COMPACT
    writes++;
#endif
    raw_write(a, v);
}
static uint64_t rq(void *x, uint64_t a) {
    if (!in_ws(a) || a - WS > sizeof workspace - 8) {
        last_a = a;
        stop("DENIED SRAM64", -1);
    }
#ifdef DDR_COMPACT
    (void)x;
    /* 前面已验证完整 8 字节范围和 4 字节对齐。保留两次 32 位访问。 */
    uint64_t lo = *(volatile uint32_t *)(uintptr_t)a;
    uint64_t hi = *(volatile uint32_t *)(uintptr_t)(a + 4);
#else
    uint64_t lo = rd(x, a), hi = rd(x, a + 4);
#endif
    return lo | (hi << 32);
}
static uint64_t counter(void) {
    uint64_t x;
    __asm__ volatile("isb; mrs %0, CNTPCT_EL0" : "=r"(x));
    return x;
}
static int moves(void) {
    uint64_t t = counter();
    for (unsigned j = 0; j < 10000; j++)
        if (counter() != t)
            return 1;
    return 0;
}
static void timer(void) {
    uint64_t hz = 24000000;
    __asm__ volatile("msr cntfrq_el0,%0; isb" ::"r"(hz) : "memory");
    if (!moves()) {
        static const unsigned off[] = {4, 0x14, 0x18, 8, 4};
        static const uint32_t v[] = {0, ~0u, ~0u, 0, 1};
        for (unsigned i = 0; i < 5; i++)
            raw_write(0xfd8c8000ull + off[i], v[i]);
    }
    if (!moves())
        stop("TIMER STOP", -1);
    msg("TIMER PASS\n");
}
static void delay(void *x, uint32_t us) {
    (void)x;
    uint64_t t = counter(), n = (uint64_t)us * 24;
    for (unsigned i = 0; i < 10000000; i++)
        if (counter() - t >= n)
            return;
    stop("TIMER TIMEOUT", -1);
}
static int temp_ok(uint64_t a) {
    return approved && result.stage == V1848_MAIN_WALK && !(a & 3) && (a >> 33) < 4 &&
           (a & 0x1ffffffffull) < 64;
}
static uint32_t dr(void *x, uint64_t a) {
    (void)x;
    if (!temp_ok(a)) {
        last_a = a;
        stop("DENIED TEMP DRAM READ", -1);
    }
    return raw_read(a);
}
static void dw(void *x, uint64_t a, uint32_t v) {
    (void)x;
    if (!temp_ok(a)) {
        last_a = a;
        stop("DENIED TEMP DRAM WRITE", -1);
    }
    raw_write(a, v);
}
static const dfs_prepare_io io = {0, rd, wr, rq, 0}, dram = {0, dr, dw, 0, 0};
static int approve(void *x, uint64_t h, uint64_t r, const struct vendor1848_50bc_result *m) {
    (void)x;
    uint32_t g[27], c[3], p[2][2] = {{0}};
    if (h != H || r != B || m->stage != 7 || m->type_rank != 0x4000f000u)
        return -1;
    for (unsigned i = 0; i < 3; i++)
        c[i] = rd(0, r + 0x1b0 + 4 * i);
    for (unsigned ch = 0; ch < 4; ch++) {
        for (unsigned i = 0; i < 27; i++)
            g[i] = rd(0, r + 108 * ch + 4 * i);
        if (vendor1848_pack1174(g, c, ch, p[ch / 2]))
            return -1;
        if (raw_read(0xfe00000cull + 0x2000 * ch) != 0x40)
            return -2;
    }
    for (unsigned i = 0; i < 4; i++) {
        uint32_t got = raw_read(0xfd58a208ull + 4 * i);
#if !defined(DDR_RETURN_ROM) || defined(DDR_VERBOSE)
        val("TEMP MAP ", got);
#endif
        if (got != p[i / 2][i % 2]) {
            val("actual map ", got);
            val("EXPECTED ", p[i / 2][i % 2]);
            return -2;
        }
    }
    approved = 1;
    msg("TEMP MAP READBACK PASS\n");
    return 0;
}
static void cold(void) {
    for (unsigned j = 0; j < 4; j++)
        if (raw_read(0xfd58a208ull + 4 * j))
            stop("NOT COLD MAP", -1);
    if ((raw_read(0xf7010014ull) & 7) || raw_read(0xfd8d8110ull))
        stop("NOT COLD CTL", -1);
    for (unsigned j = 0; j < 4; j++) {
        uint64_t p = 0xfd800000ull + 0x4000 * j;
        if (raw_read(p) != 0x8073 || raw_read(p + 4) != 1 || raw_read(p + 0x20) != 0x8073 ||
            raw_read(p + 0x24) != 1)
            stop("NOT COLD PLL", -1);
        dsu_saved[j] = raw_read(0xfe0100f0ull + 4 * j);
        if (dsu_saved[j] != 0xffff)
            stop("NOT COLD DSU", -1);
    }
    msg("COLD PASS\n");
    for (unsigned j = 0; j < 4; j++) {
        pending |= 1u << j;
        raw_write(0xfe0100f0ull + 4 * j, 0);
    }
    for (unsigned j = 0; j < 4; j++)
        if (raw_read(0xfe0100f0ull + 4 * j))
            stop("DSU READBACK FAIL", -1);
    msg("DSU PASS\n");
}
/* Fixed, independently linked stage2; return to SRAM before restoring
 * cold firewall state. No external payload or permanent handoff. */
extern const uint32_t stage2_blob_start[], stage2_blob_end[];
static void exec_test(void) {
#ifdef DDR_RETURN_ROM
    /* Match the measured stock DDR CODE472 state, not the cold reset state. */
    for (unsigned j = 0; j < 16; j++)
        if (raw_read(0xfe010000ull + 4 * j) != (j ? 0u : 0xffff0000u))
            stop("ROM FW REGION MISMATCH", -1);
    for (unsigned j = 0; j < 2; j++)
        if (raw_read(0xfe010040ull + 4 * j) != 0xffffffffu)
            stop("ROM FW MASTER MISMATCH", -1);
    for (unsigned j = 0; j < 4; j++)
        if (raw_read(0xfe0100f0ull + 4 * j))
            stop("ROM FW CONTROL MISMATCH", -1);
    for (unsigned j = 0; j < 4; j++)
        if (raw_read(0xfd58a208ull + 4 * j) != ((j & 1) ? 0x30001005u : 0x32c512c5u))
            stop("ROM DDR MAP MISMATCH", -1);
    raw_write(0x02000000ull, 0x1848c047u);
    if (raw_read(0x02000000ull) != 0x1848c047u)
        stop("ROM DDR TEST FAIL", -1);
    msg("REFERENCE POLICY PASS\n");
#elif defined(DDR_ENTRY_ABI)
    static const char *const names[] = {"ENTRY X0 ",   "ENTRY X1 ",   "ENTRY X2 ",
                                        "ENTRY X3 ",   "ENTRY LR ",   "ENTRY SP ",
                                        "ENTRY VBAR ", "ENTRY DAIF ", "ENTRY SPSEL "};
    for (unsigned j = 0; j < 9; j++)
        val(names[j], boot_entry_state[j]);
    msg("BOOTROM ENTRY SNAPSHOT PASS\n");
#else
    const uint64_t a = 0x02000000ull, b = 0x04001000ull;
    unsigned n = (unsigned)(((uintptr_t)stage2_blob_end - (uintptr_t)stage2_blob_start) / 4);
    if (!n || n > 128)
        stop("DDR STAGE2 SIZE", -1);
    for (unsigned j = 0; j < n; j++)
        raw_write(a + 4 * j, stage2_blob_start[j]);
    for (unsigned j = 0; j < n; j++)
        if (raw_read(a + 4 * j) != stage2_blob_start[j])
            stop("DDR CODE MISMATCH", -1);
    raw_write(a + 0x1000, 0xffffffffu);
    raw_write(b - 4, 0);
    __asm__ volatile("dsb sy; ic iallu; dsb sy; isb" ::: "memory");
    msg("DDR C ENTER\n");
#ifdef DDR_STAGE2_USB
    uint32_t x = ((uint32_t(*)(uint64_t, int (*)(uint64_t, uint32_t *),
                               void (*)(const char *, uint64_t)))(uintptr_t)a)(b, probe32, val);
#else
    uint32_t x = ((uint32_t(*)(uint64_t))(uintptr_t)a)(b);
#endif
    val("DDR C RESULT ", x);
    if (x != 0xdd061848u || raw_read(a + 0x1000) != 0xdd061848u)
        stop("DDR C MISMATCH", -1);
#ifdef DDR_STAGE2_USB
    msg("USB PROBE COMPLETE\n");
#else
    msg("DDR C DATA BSS STACK PASS\n");
#endif
#endif
}
static void boot_check_sram(void) {
#ifdef DDR_LARGE_SRAM
    extern const uint32_t __sram_image_probe[];
    static const uint32_t expected[] = {0x534c3238u, 0x13579bdfu, 0x2468ace0u, 0x8badf00du};
    val("SRAM IMAGE PROBE ADDRESS ", (uintptr_t)__sram_image_probe);
    for (unsigned i = 0; i < 4; i++)
        if (raw_read((uintptr_t)&__sram_image_probe[i]) != expected[i])
            stop("SRAM LARGE IMAGE PROBE FAIL", -1);
    msg("SRAM LARGE IMAGE PROBE PASS\n");
    val("SRAM WORKSPACE ", WS);
#endif
}

/* Build-selected handoff; keep the tested priority and fail-stop paths. */
static void boot_handoff(void) {
#ifdef DDR_SINGLE_IMAGE
    /* This separate MaskROM-only artifact must not silently boot the
     * installed eMMC image or fall back to EP0 upload. */
    extern void single_boot_try(void);
    single_boot_try();
    stop("embedded loader handoff failed", -1);
#endif
#ifdef DDR_NO_RETURN
    extern void direct_usb_main(void);
#ifdef DDR_EMMC_BOOT
    extern void flash_boot_try(void);
    flash_boot_try();
    msg("flash boot unavailable; USB rescue\n");
#endif
    msg("ddr ready; usb takeover\n");
    direct_usb_main();
    stop("usb takeover failed", -1);
#elif defined(DDR_RETURN_ROM)
    /* Keep precisely the stock reference policy for this RAM-only handoff.
  * Error exits still restore cold state. No permanent security policy claim. */
    msg("RETURN TO BOOTROM\n");
    pending = 0;
    return;
#else
    if (restore())
        stop("DSU RESTORE FAIL", -1);
    msg("DSU RESTORED\n");
    stop("DDR1848 DIAGNOSTIC COMPLETE; NO HANDOFF", 0);
#endif
}

void boot_main(void) {
    static const struct {
        uint64_t a;
        uint32_t v;
    } init[] = {{0xfd5f4000ull, 0x0ff00880},
                {0xfd5f800cull, 0x0ff00aa0},
                {UART + 0xc, 0x83},
                {UART, 1},
                {UART + 4, 0},
                {UART + 0xc, 3},
                {UART + 0x98, 1},
                {UART + 4, 0},
                {UART + 8, 7}};
    for (unsigned j = 0; j < sizeof init / sizeof init[0]; j++)
        if (!probe_store32(init[j].a, init[j].v))
            halt();
    msg("\n=================RK3588 SYSTEM BOOT======================\n");
    boot_log_start();
    boot_check_sram();
    timer();
    boot_trace("cold(): pll / dsu\n");
    cold();
    native = (dfs_native){&io, delay, 0, 24000000, POLLS, 0};
    boot_trace("vendor1848_main(): start\n");
    int rc = vendor1848_main(&native, WS, sizeof workspace, &dram, approve, 0, &result);
    if (rc)
        stop("DDR1848 INIT FAIL", rc);
    approved = 0;
    boot_log_trained();
    val("CAPACITY FROM GEOMETRY ", result.map.capacity);
    boot_trace("main_final_registers(): start\n");
    rc = main_final_registers(&native, H);
    if (rc)
        stop("CE24 FAIL", rc);
    msg("CE24 PASS\n"); /* V2 showed restore revokes DRAM access. Test first; restore before halt, never hand off this temporary state. */
    boot_trace("exec_test(): verify rom handoff\n");
    exec_test();
    boot_handoff();
}

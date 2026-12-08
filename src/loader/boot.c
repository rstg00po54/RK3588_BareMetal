#include <stdint.h>
#include "loader_log_stamp.h"
#include "loader_log.h"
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
static unsigned approved, pending, reporting;
static uint32_t dsu_saved[4];
static dfs_native native;
static uint64_t counter(void);
static unsigned log_timer_ready, log_line_start = 1;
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
        if (log_line_start && *s != '\r' && *s != '\n') {
            if (log_timer_ready)
                loader_log_stamp(put, counter());
            log_line_start = 0;
        }
        if (*s == '\n') {
            put('\r');
            log_line_start = 1;
        }
        char c = *s++;
        if (c >= 'A' && c <= 'Z')
            c = (char)(c + ('a' - 'A'));
        put(c);
    }
}
void boot_message(const char *s) {
    msg(s);
}
static void val(const char *s, uint64_t v) {
    msg(s);
    for (int i = 60; i >= 0; i -= 4)
        put("0123456789abcdef"[(v >> i) & 15]);
    msg("\n");
}
/* Keep detailed training checkpoints available without flooding normal boot. */
#define boot_trace(s) do { if (loader_log_verbose) msg(s); } while (0)
#define boot_debug_val(s,v) do { if (loader_log_verbose) val(s,v); } while (0)
static void boot_log_start(void) {
    boot_trace("ddr1848 gcc direct v6\n");
    boot_trace("timer(): 24 mhz\n");
}
static void boot_log_trained(void) {
    boot_trace("vendor1848_prefix(): pass\nvendor1848_vref_gates(): pass\n"
        "vendor1848_50bc(): pass\nvendor1848_walk(): pass\n"
        "vendor1848_late_channel(): pass\n");
    boot_debug_val("trained channels ", result.trained);
    boot_trace("main_map_lp4_native(): pass\n");
}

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
static int in_ws(uint64_t a) {
    return !(a & 3) && a >= WS && a - WS <= sizeof workspace - 4;
}
static uint32_t rd(void *x, uint64_t a) {
    (void)x;
    if (in_ws(a))
        return *(volatile uint32_t *)(uintptr_t)a;
    last_a = a;
    if (!vendor1848_mmio_allowed(a, 0))
        stop("DENIED READ", -1);
    return raw_read(a);
}
static void wr(void *x, uint64_t a, uint32_t v) {
    (void)x;
    if (in_ws(a)) {
        *(volatile uint32_t *)(uintptr_t)a = v;
        return;
    }
    last_a = a;
    last_v = v;
    if (!vendor1848_mmio_allowed(a, 1))
        stop("DENIED WRITE", -1);
    raw_write(a, v);
}
static uint64_t rq(void *x, uint64_t a) {
    if (!in_ws(a) || a - WS > sizeof workspace - 8) {
        last_a = a;
        stop("DENIED SRAM64", -1);
    }
    (void)x;
    /* 前面已验证完整 8 字节范围和 4 字节对齐。保留两次 32 位访问。 */
    uint64_t lo = *(volatile uint32_t *)(uintptr_t)a;
    uint64_t hi = *(volatile uint32_t *)(uintptr_t)(a + 4);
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
    boot_trace("TIMER PASS\n");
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
        if (got != p[i / 2][i % 2]) {
            val("actual map ", got);
            val("EXPECTED ", p[i / 2][i % 2]);
            return -2;
        }
    }
    approved = 1;
    boot_trace("TEMP MAP READBACK PASS\n");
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
    boot_trace("COLD PASS\n");
    for (unsigned j = 0; j < 4; j++) {
        pending |= 1u << j;
        raw_write(0xfe0100f0ull + 4 * j, 0);
    }
    for (unsigned j = 0; j < 4; j++)
        if (raw_read(0xfe0100f0ull + 4 * j))
            stop("DSU READBACK FAIL", -1);
    boot_trace("DSU PASS\n");
}
/* Validate the measured DDR and firewall state before handing off. */
static void exec_test(void) {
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
    boot_trace("REFERENCE POLICY PASS\n");
}
static void boot_check_sram(void) {
    extern const uint32_t __sram_image_probe[];
    static const uint32_t expected[] = {0x534c3238u, 0x13579bdfu, 0x2468ace0u, 0x8badf00du};
    boot_debug_val("SRAM IMAGE PROBE ADDRESS ", (uintptr_t)__sram_image_probe);
    for (unsigned i = 0; i < 4; i++)
        if (raw_read((uintptr_t)&__sram_image_probe[i]) != expected[i])
            stop("SRAM LARGE IMAGE PROBE FAIL", -1);
    boot_trace("SRAM LARGE IMAGE PROBE PASS\n");
    boot_debug_val("SRAM WORKSPACE ", WS);
}

/* The selected image supplies its handoff; failure never returns to ROM. */
extern const char *boot_handoff(void);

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
    log_timer_ready = 1;
    msg("Timer ready: 24 MHz\n");
    boot_trace("cold(): pll / dsu\n");
    cold();
    native = (dfs_native){&io, delay, 0, 24000000, POLLS, 0};
    msg("DDR: training LPDDR4 at 1848 MHz...\n");
    boot_trace("vendor1848_main(): start\n");
    int rc = vendor1848_main(&native, WS, sizeof workspace, &dram, approve, 0, &result);
    if (rc)
        stop("DDR1848 INIT FAIL", rc);
    approved = 0;
    boot_log_trained();
    boot_debug_val("CAPACITY FROM GEOMETRY ", result.map.capacity);
    boot_trace("main_final_registers(): start\n");
    rc = main_final_registers(&native, H);
    if (rc)
        stop("CE24 FAIL", rc);
    boot_trace("CE24 PASS\n"); /* V2 showed restore revokes DRAM access. Test first; restore before halt, never hand off this temporary state. */
    boot_trace("exec_test(): verify rom handoff\n");
    exec_test();
    msg("DDR: ready\n");
    stop(boot_handoff(), -1);
}

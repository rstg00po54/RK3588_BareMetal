/* Fixed-board experimental DDR bring-up. Default is locked. No flash,
 * persistent firewall changes, boot handoff, or execution from DDR.
 * Optional original DSU prelude is limited to isolated cold-board tests. */
#include "../ddr_cold/main528_access.h"
#include "../ddr_cold/cold528_guard.h"
#include "../ddr_cold/post528_dsu_prelude.h"
#include "../ddr_cold/post528_phase_mem.h"
#include "../ddr_cold/post528_range.h"
#include "../ddr_cold/post528_scan_boundary.h"
#if defined(DDR528_VENDOR_PHYSICAL) &&                                                             \
    (!defined(DDR528_DIRECT_DB) || !defined(DDR528_PHASE_MEM_DIAG) ||                              \
     !defined(DDR528_VENDOR_DSU_PRELUDE) || defined(DDR528_SKIP_LATE_TRAINING) ||                  \
     defined(DDR528_RETAIN_ZERO_SCORES))
#error Physical alignment requires direct cold diagnostics, full original late training, no bypass or retention
#endif
#if defined(DDR528_MODE8_ZERO_OFFSET) && !defined(DDR528_MODE8_COMPARE)
#error Zero offset experiment requires MODE8 comparison
#endif
#if defined(DDR528_MODE8_COMPARE) && !defined(DDR528_LATE_SPLIT)
#error MODE8 comparison requires split diagnostic
#endif
#if defined(DDR528_LATE_SPLIT) &&                                                                  \
    (!defined(DDR528_SKIP_LATE_TRAINING) || defined(DDR528_RANGE_TEST))
#error Split diagnostic requires baseline bypass and no range test
#endif
#if defined(DDR528_RANGE_TEST) && !defined(DDR528_SKIP_LATE_TRAINING)
#error Range test requires explicitly selected A/B baseline
#endif
#if defined(DDR528_PHASE_MEM_DIAG) &&                                                              \
    (!defined(DDR528_COLD_SIGNATURE) || !defined(DDR528_ALLOW_TEMP_WALK))
#error Phase memory diagnostics require reviewed cold signature and explicit walk enable
#endif
#if defined(DDR528_SKIP_LATE_TRAINING) &&                                                          \
    (!defined(DDR528_PHASE_MEM_DIAG) || defined(DDR528_RETAIN_ZERO_SCORES) ||                      \
     !defined(DDR528_VENDOR_DSU_PRELUDE))
#error Late bypass requires phase diagnostics and vendor prelude; incompatible with retention experiment
#endif
#if defined(DDR528_RETAIN_ZERO_SCORES) && !defined(DDR528_PHASE_MEM_DIAG)
#error Zero-score experiment requires phase memory diagnostics
#endif
#if defined(DDR528_VENDOR_DSU_PRELUDE) &&                                                          \
    (!defined(DDR528_COLD_SIGNATURE) || !defined(DDR528_ALLOW_TEMP_WALK))
#error Vendor DSU experiment requires reviewed signature and explicit temporary-walk enable
#endif
extern int probe32(uintptr_t, uint32_t *);
extern int probe_store32(uintptr_t, uint32_t);
#define SYS(reg)                                                                                   \
    ({                                                                                             \
        uint64_t x;                                                                                \
        __asm__ volatile("mrs %0, " #reg : "=r"(x));                                               \
        x;                                                                                         \
    })
#define UART 0xfeb50000UL
#define SCRATCH 0x02000000UL
volatile uint32_t main528_status, main528_reads, main528_writes, main528_value;
volatile uintptr_t main528_address;
volatile uint64_t main528_esr, main528_elr, main528_far;
struct cold528_snapshot main528_snapshot;
struct main528_result main528_state;
static struct main528_access policy;
static volatile unsigned fatal_reporting;
static const uint8_t tags[780], param[320];
static void halt(void)
{
    for (;;)
        __asm__ volatile("wfe");
}
/* UART is a separate, pre-existing SRAM-shell debug path; no UART setup. */
static void tx(char c)
{
    uint32_t v;
    for (unsigned j = 0; j < 20000; j++)
    {
        if (!probe32(UART + 0x14, &v))
            return;
        if (v & 0x20)
        {
            (void)probe_store32(UART, (uint8_t)c);
            return;
        }
    }
}
static void msg(const char *s)
{
    while (*s)
    {
        if (*s == '\n')
            tx('\r');
        tx(*s++);
    }
}
static void hex(uint64_t v)
{
    for (int j = 60; j >= 0; j -= 4)
        tx("0123456789abcdef"[(v >> j) & 15]);
}
static void val(const char *s, uint64_t v)
{
    msg(s);
    hex(v);
    msg("\n");
}
#ifdef DDR528_VENDOR_DSU_PRELUDE
static struct dsu528_state dsu;
static int dsu_rd(void *ctx, uintptr_t a, uint32_t *v)
{
    (void)ctx;
    return probe32(a, v) ? 0 : -1;
}
static int dsu_wr(void *ctx, uintptr_t a, uint32_t v)
{
    (void)ctx;
    return probe_store32(a, v) ? 0 : -1;
}
static const struct dsu528_io dsu_io = {0, dsu_rd, dsu_wr};
static int restore_dsu(void)
{
    if (!dsu.pending)
        return 0;
    int rc = dsu528_prelude_restore(&dsu_io, &dsu);
    val("DSU restore rc ", (uint32_t)rc);
    val("DSU pending ", dsu.pending);
    return rc;
}
#else
static int restore_dsu(void)
{
    return 0;
}
#endif
static void stop(uint32_t s)
{
    main528_status = s;
    val("status ", s);
    val("stage ", main528_state.stage);
    val("channel ", main528_state.ch);
    val("address ", main528_address);
    val("value ", main528_value);
    val("reads ", main528_reads);
    val("writes ", main528_writes);
    if (s == 0x528f00fc || s == 0x528f00fb)
    {
        val("ESR ", main528_esr);
        val("ELR ", main528_elr);
        val("FAR ", main528_far);
    }
    if (restore_dsu())
    {
        main528_status = 0x528f00f2;
        msg("DSU restore failed; power-cycle required\n");
    }
    halt();
}
void boot_fatal(uint64_t e, uint64_t l, uint64_t f)
{
    main528_esr = e;
    main528_elr = l;
    main528_far = f;
    main528_status = 0x528f00fe;
    if (!fatal_reporting)
    {
        fatal_reporting = 1;
        msg("FATAL EL3\n");
        val("ESR ", e);
        val("ELR ", l);
        val("FAR ", f);
        val("last address ", main528_address);
        (void)restore_dsu();
    }
    halt();
}
static int preallowed(uintptr_t a)
{
    if (a & 3)
        return 0;
    if ((a >= 0xfd58a208UL && a <= 0xfd58a214UL) || a == 0xf7010014UL || a == 0xfd8d8110UL ||
        a == 0xfd7c0280UL || a == 0xfd7c0304UL)
        return 1;
    for (unsigned ch = 0; ch < 4; ch++)
    {
        uintptr_t p = 0xfd800000UL + ch * 0x4000UL;
        if (a == p || a == p + 4 || a == p + 0x20 || a == p + 0x24 || a == p + 0xa00 ||
            a == 0xfd7c0000UL + 4 * (0x294 + ch + ch / 2) ||
            a == (ch < 2 ? 0xfd59c000UL : 0xfd59d000UL) + 0x130 + (ch & 1) * 4)
            return 1;
    }
    return 0;
}
static uint32_t load(uintptr_t a)
{
    uint32_t v;
    main528_address = a;
    if (!probe32(a, &v))
        stop(0x528f00fc);
    main528_value = v;
    main528_reads++;
    return v;
}
static void store(uintptr_t a, uint32_t v)
{
    main528_address = a;
    main528_value = v;
    if (!probe_store32(a, v))
        stop(0x528f00fb);
    main528_writes++;
}
static uint32_t pread(void *ctx, uintptr_t a)
{
    (void)ctx;
    if (!preallowed(a))
    {
        main528_address = a;
        stop(0x528f00fd);
    }
    val("PRE R ", a);
    uint32_t v = load(a);
    val("PRE V ", v);
    return v;
}
static uint32_t rd(void *ctx, uintptr_t a)
{
    (void)ctx;
    if (!main528_access_allowed(&policy, a, 0))
    {
        main528_address = a;
        stop(0x528f00fd);
    }
    uint32_t v = load(a);
    if (policy.slot == 14)
    {
        val("FINAL R ", a);
        val("FINAL V ", v);
    }
    return v;
}
static void wr(void *ctx, uintptr_t a, uint32_t v)
{
    (void)ctx;
    if (!main528_access_allowed(&policy, a, 1))
    {
        main528_address = a;
        main528_value = v;
        stop(0x528f00fd);
    }
    store(a, v);
}
static void delay(void *ctx, unsigned us)
{
    (void)ctx;
    uint64_t t = SYS(CNTPCT_EL0);
    for (unsigned j = 0; j < 1000000; j++)
        if (SYS(CNTPCT_EL0) - t >= 24ULL * us)
            return;
    stop(0x528f00fa);
}
#ifdef DDR528_COLD_SIGNATURE
#include DDR528_COLD_SIGNATURE
static int matches(const struct cold528_snapshot *s)
{
    if (s->mode != expected_cold.mode || s->sel != expected_cold.sel)
        return 0;
    for (unsigned ch = 0; ch < 4; ch++)
        if (s->reset[ch] != expected_cold.reset[ch] ||
            s->phy_reset[ch] != expected_cold.phy_reset[ch] || s->grf[ch] != expected_cold.grf[ch])
            return 0;
    return 1;
}
#endif
#ifdef DDR528_PHASE_MEM_DIAG
/* Extra destructive diagnostics on exactly the already isolated windows.
 * Mismatch is reported and latched; no DDR execution or handoff. A bus
 * fault remains terminal through load/store. No MMIO policy extension. */
static unsigned diag_bad;
static int diag_allowed(unsigned temporary, uint64_t a)
{
    if (a & 3)
        return 0;
    if (temporary)
        return policy.slot >= 10 && policy.slot <= 14 && main528_state.final.stage == 0 &&
               a >> 33 < 4 && (a & UINT64_C(0x1ffffffff)) < 64;
    return policy.slot == 14 &&
           (main528_state.final.stage == 3 || main528_state.final.stage == 5) && a >= SCRATCH &&
           a < SCRATCH + 256;
}
static int diag_read(void *ctx, uint64_t a, uint32_t *v)
{
    if (!v || !diag_allowed(*(unsigned *)ctx, a))
        return -1;
    *v = load((uintptr_t)a);
    return 0;
}
static int diag_write(void *ctx, uint64_t a, uint32_t v)
{
    if (!diag_allowed(*(unsigned *)ctx, a))
        return -1;
    store((uintptr_t)a, v);
    return 0;
}
static void phase_diag(const char *name, unsigned temporary, unsigned fresh, uint32_t seed)
{
    msg("DIAG ");
    msg(name);
    msg("\n");
    struct phase528_result d;
    const struct phase528_io i = {&temporary, diag_read, diag_write};
    int rc = phase528_mem_check(&i, temporary, fresh, seed, &d);
    if (rc)
    {
        val("DIAG rc ", (uint32_t)rc);
        stop(0x528f00f1);
    }
    for (unsigned j = 0; j < d.windows; j++)
    {
        const struct phase528_bank *b = &d.bank[j];
        val("DIAG bank ", j);
        val("DIAG reads ", b->count);
        val("DIAG bad ", b->bad);
        if (b->bad)
        {
            val("DIAG first ", b->first);
            val("DIAG expected ", b->expected);
            val("DIAG actual ", b->actual);
            val("DIAG left16 ", b->left16);
            val("DIAG right16 ", b->right16);
        }
#if defined(DDR528_SKIP_LATE_TRAINING) || defined(DDR528_VENDOR_PHYSICAL)
        diag_bad += b->bad;
#else
        if (fresh)
            diag_bad += b->bad;
#endif
    }
}
#if defined(DDR528_MODE8_COMPARE) || defined(DDR528_VENDOR_PHYSICAL)
/* Log already collected training results. No extra training MMIO. */
static void mode8_report(const char *label, unsigned ch, const struct cold_mode8_result *m)
{
    msg(label);
    msg("\n");
    val("MODE8 channel ", ch);
    val("MODE8 period ", m->period);
    val("MODE8 coarse lo ", m->coarse_lo);
    val("MODE8 coarse hi ", m->coarse_hi);
    for (unsigned j = 0; j < 10; j++)
    {
        val("MODE8 sample ", j);
        val("MODE8 raw ", m->raw[j]);
        val("MODE8 fine ", m->fine[j]);
    }
}
#endif
static void late_report(const struct main528_result *r, unsigned ch)
{
    val("DIAG late ch ", ch);
    if (r->bypassed_mask & (1U << ch))
    {
        msg("DIAG late BYPASSED\n");
        return;
    }
    val("DIAG group0 ", r->late.groups[0]);
    val("DIAG group1 ", r->late.groups[1]);
    for (unsigned j = 0; j < 16; j++)
        val("DIAG lane ", r->late.lanes[j]);
    val("DIAG period ", r->late.mode8.period);
#ifdef DDR528_VENDOR_PHYSICAL
    mode8_report("MODE8 third", ch, &r->late.mode8);
#endif
    val("DIAG zero scores ", r->late.zero_scores);
    val("DIAG restored taps ", r->late.restored_taps);
}
#endif
static int gate(void *ctx, const struct main528_result *r)
{
    (void)ctx;
    if (main528_access_enter(&policy, r->stage, r->ch))
        return -90;
    val("stage ", r->stage);
    val("channel ", r->ch);
#if defined(DDR528_MODE8_COMPARE) || defined(DDR528_VENDOR_PHYSICAL)
    if (r->stage == MAIN528_SECOND)
        for (unsigned ch = 0; ch < 4; ch++)
            mode8_report("MODE8 first", ch, &r->probe.channel[ch].mode8);
    if (r->stage == MAIN528_TRAIN && r->ch)
        mode8_report("MODE8 second", r->ch - 1, &r->mode8);
    if (r->stage == MAIN528_POST50)
        mode8_report("MODE8 second", 3, &r->mode8);
#endif
#ifdef DDR528_PHASE_MEM_DIAG
    if (r->stage == MAIN528_LATE)
    {
        if (!r->ch)
        {
            phase_diag("TEMP_BEFORE_LATE_FRESH", 1, 1, 0);
#if defined(DDR528_LATE_SPLIT) || defined(DDR528_VENDOR_PHYSICAL)
            if (diag_bad)
                return -92;
#endif
        }
        else
        {
            late_report(r, r->ch - 1);
            phase_diag("TEMP_AFTER_CHANNEL_RETAIN", 1, 0, 0);
#if defined(DDR528_RETAIN_ZERO_SCORES) || defined(DDR528_LATE_SPLIT) ||                            \
    defined(DDR528_VENDOR_PHYSICAL)
            phase_diag("TEMP_AFTER_CHANNEL_FRESH", 1, 1, 0);
#endif
        }
#ifdef DDR528_LATE_SPLIT
        /* Gate is already in this channel's late whitelist slot. The normal
   * flow bypasses its late path. All probes occur after resume. */
        struct post528_late_result result;
        const struct cold_io io = {0, rd, wr, delay};
        val("SPLIT channel ", r->ch);
#ifdef DDR528_MODE8_COMPARE
#ifdef DDR528_MODE8_ZERO_OFFSET
        unsigned kind = r->ch == 2 ? 0 : 3;
#else
        unsigned kind = (r->ch == 0 || r->ch == 3) ? 3 : 0;
#endif
#else
        unsigned kind = r->ch;
#endif
        msg(kind == 0   ? "SPLIT pause/resume only\n"
            : kind == 1 ? "SPLIT first sweep only\n"
            : kind == 2 ? "SPLIT both sweeps, no MODE8\n"
                        : "SPLIT MODE8 only\n");
        int rc;
#ifdef DDR528_MODE8_ZERO_OFFSET
        if (r->ch == 0 || r->ch == 3)
        {
            struct post528_scan_saved saved = {0};
            result = (struct post528_late_result){0};
            msg("MODE8 experiment: zero additional offset\n");
            result.stage = 1;
            rc = post528_scan_pause(&io, r->ch, 1000, &saved);
            if (!rc)
            {
                result.stage = 5;
                rc = cold_train528_mode8_zero_offset(&io, r->ch, 1000, &result.mode8);
            }
            if (!rc)
            {
                result.stage = 6;
                rc = post528_scan_resume(&io, r->ch, &saved);
            }
            if (!rc)
                result.stage = 7;
        }
        else
#endif
            rc = post528_late_subset(&io, r->ch, 1000, kind, &result);
        val("SPLIT rc ", (uint32_t)rc);
        val("SPLIT substage ", result.stage);
        if (rc)
            return rc;
#ifdef DDR528_MODE8_COMPARE
        if (kind == 3)
            mode8_report("MODE8 third", r->ch, &result.mode8);
#endif
#endif
    }
    else if (r->stage == MAIN528_FINAL)
    {
        late_report(r, 3);
        phase_diag("TEMP_AFTER_ALL_LATE_RETAIN", 1, 0, 0);
        phase_diag("TEMP_AFTER_ALL_LATE_FRESH", 1, 1, 0x5aa5c33cU);
#ifdef DDR528_LATE_SPLIT
        val("SPLIT total diagnostic errors ", diag_bad);
        return -93; /* Always stop before mapping, even if all samples pass. */
#endif
#if defined(DDR528_RETAIN_ZERO_SCORES) || defined(DDR528_SKIP_LATE_TRAINING) ||                    \
    defined(DDR528_VENDOR_PHYSICAL)
        val("DIAG errors before map ", diag_bad);
        if (diag_bad)
            return -92;
#endif
    }
#endif
    if (r->stage == MAIN528_WALK)
    {
#ifndef DDR528_ALLOW_TEMP_WALK
        return -91;
#else
        /* All 64 locations must be readable before any destructive store.
   * Readability does not prove correct mapping; explicit opt-in required. */
        for (unsigned ch = 0; ch < 4; ch++)
        {
            val("TEMP window ", (uint64_t)ch << 33);
            for (unsigned j = 0; j < 16; j++)
                (void)load(((uint64_t)ch << 33) + 4 * j);
        }
        msg("TEMP pre-read PASS\n");
#endif
    }
    return 0;
}
static int memwrite(void *ctx, uint64_t a, uint32_t v)
{
    (void)ctx;
    if (!main528_access_walk(&policy, a))
        return -1;
#ifdef DDR528_ALLOW_TEMP_WALK
    store(a, v);
    return 0;
#else
    (void)v;
    return -1;
#endif
}
static int memread(void *ctx, uint64_t a, uint32_t *v)
{
    (void)ctx;
    if (!v || !main528_access_walk(&policy, a))
        return -1;
#ifdef DDR528_ALLOW_TEMP_WALK
    *v = load(a);
    return 0;
#else
    return -1;
#endif
}
/* This is a DDR diagnostic, not a loader: deliberately omit both payloads. */
static int publish(void *ctx, uintptr_t a, const uint8_t *p, size_t n)
{
    (void)ctx;
    (void)p;
    if (policy.slot != 14 || !((a == 0x1fe000 && n == 780) || (a == 0x104000 && n == 320)))
        return -1;
#ifdef DDR528_PHASE_MEM_DIAG
    if (a == 0x1fe000)
        phase_diag("MAP_BEFORE_CE24_FRESH", 0, 1, 0);
    else
    {
        phase_diag("AFTER_CE24_RETAIN", 0, 0, 0);
        phase_diag("AFTER_CE24_FRESH", 0, 1, 0x5aa5c33cU);
    }
#endif
    msg("handoff intentionally skipped\n");
    return 0;
}
#ifdef DDR528_ALLOW_TEMP_WALK
static void scratch(void)
{
    /* After final map, only the previously used isolated 4KiB scratch.
  * No security-policy workaround if access aborts. */
    for (unsigned j = 0; j < 1024; j++)
        (void)load(SCRATCH + 4 * j);
    for (unsigned k = 0; k < 3; k++)
    {
        for (unsigned j = 0; j < 1024; j++)
        {
            uint32_t v = (SCRATCH + 4 * j) ^ 0xa5c39e71U;
            store(SCRATCH + 4 * j, k == 0 ? v : k == 1 ? ~v : (j & 1 ? 0x55555555U : 0xaaaaaaaaU));
        }
        for (unsigned j = 0; j < 1024; j++)
        {
            uint32_t v = (SCRATCH + 4 * j) ^ 0xa5c39e71U;
            uint32_t expect = k == 0 ? v : k == 1 ? ~v : (j & 1 ? 0x55555555U : 0xaaaaaaaaU);
            if (load(SCRATCH + 4 * j) != expect)
            {
                val("expected ", expect);
                stop(0x528f00f9);
            }
        }
    }
}
#endif
#ifdef DDR528_RANGE_TEST
static int range_permitted(uint64_t a)
{
    return main528_state.stage == MAIN528_DONE && main528_state.rc == 0 &&
           main528_state.final.stage == 6 && main528_state.bypassed_mask == 15 &&
           policy.slot == 14 && range528_allowed(a);
}
static int range_read(void *ctx, uint64_t a, uint32_t *v)
{
    (void)ctx;
    if (!v || !range_permitted(a))
        return -1;
    *v = load((uintptr_t)a);
    return 0;
}
static int range_write(void *ctx, uint64_t a, uint32_t v)
{
    (void)ctx;
    if (!range_permitted(a))
        return -1;
    store((uintptr_t)a, v);
    return 0;
}
static void range_test(void)
{
    const struct phase528_io i = {0, range_read, range_write};
    for (unsigned k = 0; k < 3; k++)
    {
        struct range528_result r = {0};
        val("RANGE round ", k);
        int rc = range528_pass(&i, k, &r);
        val("RANGE rc ", (uint32_t)rc);
        val("RANGE phase ", r.phase);
        val("RANGE reads ", r.reads);
        val("RANGE writes ", r.writes);
        if (rc)
        {
            val("RANGE address ", r.address);
            val("RANGE expected ", r.expected);
            val("RANGE actual ", r.actual);
            stop(0x528f00f0);
        }
        msg("RANGE round PASS\n");
    }
}
#endif
#ifdef DDR528_DIRECT_DB
/* Same UART2 M0 startup as the board-tested monitor entry. No USB writes.
 * All stores go through the already installed EL3 abort handler. */
static int direct_uart(void)
{
    const struct
    {
        uintptr_t a;
        uint32_t v;
    } init[] = {{0xfd5f4000UL, 0x0ff00880},
                {0xfd5f800cUL, 0x0ff00aa0},
                {UART + 0xc, 0x83},
                {UART, 1},
                {UART + 4, 0},
                {UART + 0xc, 3},
                {UART + 0x98, 1},
                {UART + 4, 0},
                {UART + 8, 7}};
    for (unsigned j = 0; j < sizeof init / sizeof init[0]; j++)
        if (!probe_store32(init[j].a, init[j].v))
            return -1;
    return 0;
}
static int direct_counter_moves(void)
{
    uint64_t t = SYS(CNTPCT_EL0);
    for (unsigned j = 0; j < 10000; j++)
        if (SYS(CNTPCT_EL0) != t)
            return 1;
    return 0;
}
static void direct_timer(void)
{
    uint64_t hz = 24000000;
    __asm__ volatile("msr cntfrq_el0, %0; isb" ::"r"(hz) : "memory");
    if (!direct_counter_moves())
    {
        static const unsigned off[] = {4, 0x14, 0x18, 8, 4};
        static const uint32_t v[] = {0, ~0U, ~0U, 0, 1};
        for (unsigned j = 0; j < 5; j++)
        {
            val("DIRECT TIMER W ", 0xfd8c8000UL + off[j]);
            if (!probe_store32(0xfd8c8000UL + off[j], v[j]))
                stop(0x528f00fa);
        }
        __asm__ volatile("dsb sy; isb" ::: "memory");
    }
    if (!direct_counter_moves())
        stop(0x528f00fa);
    msg("DIRECT TIMER PASS\n");
}
#endif
void boot_main(void)
{
    main528_status = 0x528f0001;
    if (SYS(CurrentEL) != 12 || (SYS(SCTLR_EL3) & 0x1005))
    {
        main528_status = 0x528f00f8;
        return;
    }
#ifdef DDR528_DIRECT_DB
    if (direct_uart())
    {
        main528_status = 0x528f00f8;
        return;
    }
    msg("DDR528 DIRECT CODE471 ENTRY\n");
    direct_timer();
#endif
    if (SYS(CNTFRQ_EL0) != 24000000)
    {
        main528_status = 0x528f00f8;
        return;
    }
    msg("DDR528 physical candidate; fresh cold boot only\n");
#ifdef DDR528_VENDOR_PHYSICAL
    msg("VENDOR PHYSICAL: remove 52 known extra writes; original late training; not yet "
        "equivalent\n");
#endif
#ifdef DDR528_SKIP_LATE_TRAINING
    msg("A/B: late scan and third MODE8 bypassed; not vendor-equivalent\n");
#endif
#ifdef DDR528_LATE_SPLIT
    msg("SPLIT late training isolation; always stop before final map\n");
#ifdef DDR528_MODE8_COMPARE
#ifdef DDR528_MODE8_ZERO_OFFSET
    msg("MODE8 compare: CH0/CH3 zero offset, CH1 original third, CH2 pause control\n");
#else
    msg("MODE8 compare: CH0/CH3 third, CH1/CH2 controls\n");
#endif
#endif
#endif
    msg("preflight begin\n");
    const struct cold_io pre = {0, pread, 0, 0};
    int pre_rc = cold528_snapshot(&pre, &main528_snapshot);
    val("preflight faults ", main528_snapshot.faults);
    if (pre_rc)
        stop(0x528f00f7);
#ifndef DDR528_COLD_SIGNATURE
    msg("locked: no reviewed cold signature\n");
    stop(0x528f00f6);
#else
    if (!matches(&main528_snapshot))
        stop(0x528f00f5);
    msg("cold signature PASS\n");
#endif
    delay(0, 1);
    msg("timer PASS\n");
#ifdef DDR528_VENDOR_DSU_PRELUDE
    msg("DSU vendor 9a0 prelude; four CON words only\n");
    for (unsigned j = 0; j < 4; j++)
    {
        uint32_t v;
        if (!probe32(0xfe0100f0UL + 4 * j, &v))
            stop(0x528f00f3);
        val("DSU pre ", v);
    }
    int dsu_rc = dsu528_prelude_begin(&dsu_io, &dsu);
    val("DSU begin rc ", (uint32_t)dsu_rc);
    if (dsu_rc)
        stop(0x528f00f3);
    msg("DSU prelude PASS\n");
#endif
    const struct main528_platform p = {
        .mmio = {0, rd, wr, delay},
        .memory = {0, memwrite, memread},
        .gate = gate,
        .publish = publish,
        .tags = tags,
        .param = param,
#ifdef DDR528_RETAIN_ZERO_SCORES
        .retain_zero_scores = 1,
#endif
#ifdef DDR528_SKIP_LATE_TRAINING
        .skip_late_training = 1,
#endif
    };
    int rc = main528_flow(&p, 1000, &main528_state);
    val("flow rc ", (uint32_t)rc);
    val("late trained mask ", main528_state.late_mask);
    val("late bypassed mask ", main528_state.bypassed_mask);
    if (rc)
    {
        val("probe stage ", main528_state.probe.stage);
        val("first stage ", main528_state.probe.first.stage);
        val("second stage ", main528_state.second.stage);
        val("late stage ", main528_state.late.stage);
        val("map step ", main528_state.final.map.step);
        val("final step ", main528_state.final.stage);
        val("map addr ", main528_state.final.map.addr);
        val("map expected ", main528_state.final.map.expected);
        val("map actual ", main528_state.final.map.actual);
        stop(rc == -93 ? 0x528f0012 : rc == -91 ? 0x528f0002 : 0x528f00f4);
    }
#ifdef DDR528_ALLOW_TEMP_WALK
    scratch();
    msg("4KiB scratch PASS (not full RAM validation)\n");
#ifdef DDR528_PHASE_MEM_DIAG
    val("DIAG fresh errors total ", diag_bad);
    if (diag_bad)
        stop(0x528f00f1);
#endif
#ifdef DDR528_SKIP_LATE_TRAINING
    msg("A/B scratch PASS; late training not validated\n");
#ifdef DDR528_RANGE_TEST
    range_test();
    msg("A/B sampled range PASS; not full capacity or retention validation\n");
    stop(0x528f0011);
#else
    stop(0x528f0010);
#endif
#else
    stop(0x528f0000);
#endif
#else
    stop(0x528f00f4);
#endif
}

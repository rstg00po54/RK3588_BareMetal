/* Standalone experimental second-pass and post-second training diagnostic; optional fixed-board 4KiB map/smoke experiment; no USB restart.
 * Default build is locked read-only. An exact fresh-cold snapshot must be
 * reviewed and supplied via a generated header before writes are allowed. */
#include "../ddr_cold/second528.h"
#include "../ddr_cold/cold528_guard.h"
#include "../ddr_cold/map528.h"
#if defined(DDR528_COMBINED18_DIAG) &&                                                             \
    (!defined(DDR528_DSU_GRF_COMPARE) || defined(DDR528_PHY_POST_COMPARE))
#error Combined training comparison uses GRF-only baseline and no PHYPOST
#endif
#if defined(DDR528_PHY_POST_PULSE_ONLY) && !defined(DDR528_PHY_POST_COMPARE)
#error Pulse-only comparison requires PHY post comparison
#endif
#if defined(DDR528_PHY_POST_COMPARE) && !defined(DDR528_PHY_POST_PULSE_ONLY) &&                    \
    !defined(DDR528_ALLOW_REGRESSED_PHYPOST)
#error Full PHYPOST regressed on hardware; explicitly select PULSE_ONLY or ALLOW_REGRESSED_PHYPOST
#endif
#if defined(DDR528_PHY_POST_COMPARE) && !defined(DDR528_DSU_GRF_COMPARE)
#error PHY post comparison requires the previous GRF comparison configuration
#endif
#if defined(DDR528_DSU_GRF_COMPARE) && !defined(DDR528_DSU_REPEAT_DIAG)
#error GRF comparison requires the guarded repeat diagnostic
#endif
#if defined(DDR528_DSU_REPEAT_DIAG) && !defined(DDR528_DSU_PATTERN_DIAG)
#error Repeat diagnostic requires guarded pattern diagnostic
#endif
#if defined(DDR528_DSU_PATTERN_DIAG) &&                                                            \
    (!defined(DDR528_DSU_SECURE_DIAG) || !defined(DDR528_BUS_DIAG) ||                              \
     !defined(DDR528_COLD_SIGNATURE) || !defined(DDR528_MAP_SMOKE))
#error Pattern requires the guarded DSU cold bus diagnostic
#endif
#define SYS(reg)                                                                                   \
    ({                                                                                             \
        uint64_t x;                                                                                \
        __asm__ volatile("mrs %0, " #reg : "=r"(x));                                               \
        x;                                                                                         \
    })
#define UART 0xfeb50000UL
static uint32_t raw(uintptr_t a)
{
    return *(volatile const uint32_t *)a;
}
static void tx(char c)
{
    for (unsigned j = 0; j < 1000000; j++)
        if (raw(UART + 0x14) & 0x20)
        {
            *(volatile uint32_t *)UART = (unsigned char)c;
            return;
        }
}
static void puts1(const char *s)
{
    while (*s)
    {
        if (*s == '\n')
            tx('\r');
        tx(*s++);
    }
}
static void hex(uint64_t x)
{
    puts1("0x");
    for (int j = 60; j >= 0; j -= 4)
        tx("0123456789ABCDEF"[(x >> j) & 15]);
}
static void val(const char *s, uint64_t x)
{
    puts1(s);
    hex(x);
    puts1("\n");
}
static void flush(void)
{
    for (unsigned j = 0; j < 1000000; j++)
        if (raw(UART + 0x14) & 0x40)
            return;
}
#if defined(DDR528_BUS_DIAG) && defined(DDR528_COLD_SIGNATURE)
#include "ddr528_bus_snapshot.h"
#if (defined(DDR528_LATE_DIAG) + defined(DDR528_GRF_DIAG) + defined(DDR528_DSU_SECURE_DIAG)) > 1
#error Select only one post-map experiment
#endif
#ifdef DDR528_DSU_SECURE_DIAG
int post528_dsu_secure(const struct cold_io *, unsigned, int (*)(void));
#ifdef DDR528_DSU_PATTERN_DIAG
#include "../ddr_cold/ddr528_pattern.h"
#ifdef DDR528_DSU_REPEAT_DIAG
#include "../ddr_cold/ddr528_repeatdiag.h"
#else
#include "../ddr_cold/ddr528_bitdiag.h"
#endif
extern int probe_store32(uintptr_t, uint32_t);
static int pattern_addr(uintptr_t a)
{
    return !(a & 3) && a >= DDR528_PATTERN_BASE && a < DDR528_PATTERN_BASE + DDR528_PATTERN_BYTES;
}
static int pattern_load(uintptr_t a, uint32_t *v)
{
    return pattern_addr(a) && probe32(a, v);
}
static int pattern_store(uintptr_t a, uint32_t v)
{
    return pattern_addr(a) && probe_store32(a, v);
}
#ifdef DDR528_DSU_REPEAT_DIAG
static void repeatdiag_report(const struct repeat528_result *r)
{
    val("[REPEAT] mode ", r->mode);
    val("[REPEAT] pattern ", r->pattern);
    val("[REPEAT] address ", r->address);
    val("[REPEAT] expected ", r->expected);
    val("[REPEAT] reads ", r->reads);
    val("[REPEAT] errors ", r->bad);
    val("[REPEAT] groups ", r->groups);
    val("[REPEAT] stable wrong ", r->stable_bad);
    val("[REPEAT] variable ", r->variable);
    if (r->bad)
    {
        val("[REPEAT] first bad ", r->first_bad);
        val("[REPEAT] 1->0 ", r->low);
        val("[REPEAT] 0->1 ", r->high);
        val("[REPEAT] variation ", r->variation);
    }
    if (r->abort)
        val("[REPEAT] abort ", r->abort);
    flush();
}
static int dsu_probe(void)
{
    __asm__ volatile("dsb sy; isb" ::: "memory");
    if (!bus_reg(DDR528_PATTERN_BASE))
        return 0;
    puts1("[RAM] REPEAT528 v1; 4KiB scratch; first store follows\n");
    flush();
    int rc = ddr528_repeatdiag(pattern_load, pattern_store, repeatdiag_report);
    val("[REPEAT] rc ", (uint32_t)rc);
    flush();
    return rc == 0;
}
#else
static void bitdiag_report(const struct ddr528_bitstats *s)
{
    val("[BITS] phase ", s->phase);
    val("[BITS] reads ", s->reads);
    val("[BITS] errors ", s->errors);
    val("[BITS] 1->0 ", s->low);
    val("[BITS] 0->1 ", s->high);
    if (s->errors)
    {
        val("[BITS] first address ", s->first.address);
        val("[BITS] expected ", s->first.expected);
        val("[BITS] actual ", s->first.actual);
        for (unsigned i = 0; i < 32; i++)
            if (s->bit[i])
            {
                val("[BITS] bit ", i);
                val("[BITS] count ", s->bit[i]);
            }
        for (unsigned i = 0; i < 16; i++)
            if (s->word[i])
            {
                val("[BITS] word64 offset ", 4U * i);
                val("[BITS] word errors ", s->word[i]);
            }
    }
    flush();
}
static int dsu_probe(void)
{
    struct ddr528_pattern_result r;
    __asm__ volatile("dsb sy; isb" ::: "memory");
    if (!bus_reg(DDR528_PATTERN_BASE))
        return 0;
    puts1("[RAM] BITDIAG v2; destructive 4KiB scratch; first store follows\n");
    flush();
    int rc = ddr528_bitdiag(pattern_load, pattern_store, bitdiag_report, &r);
    val("[RAM] pattern rc ", (uint32_t)rc);
    val("[RAM] phase ", r.phase);
    val("[RAM] address ", r.address);
    val("[RAM] expected ", r.expected);
    val("[RAM] actual ", r.actual);
    flush();
    return rc == 0;
}
#endif
#else
static int dsu_probe(void)
{
    __asm__ volatile("dsb sy; isb" ::: "memory");
    return bus_reg(0x02000000UL);
}
#endif
#endif
#ifdef DDR528_LATE_DIAG
int post528_late(const struct cold_io *, unsigned);
#endif
#if defined(DDR528_GRF_DIAG) || defined(DDR528_DSU_GRF_COMPARE)
int post528_grf(const struct cold_io *, unsigned);
#endif
#endif
static __attribute__((noreturn)) void stop(const char *s)
{
    puts1(s);
    flush();
    for (;;)
        __asm__ volatile("wfe");
}
void ddr528_live_fatal(uint64_t e, uint64_t l, uint64_t f)
{
    val("[DDR528] ESR ", e);
    val("ELR ", l);
    val("FAR ", f);
    stop("[DDR528] FATAL; cold reset required\n");
}
struct ctx
{
    struct probe528_result state;
    struct first528_result second;
    uintptr_t last;
    uint32_t previous;
    unsigned have, write_enabled, second_active, post_stage, post_ch, map_enabled, dram_enabled;
    uint32_t last_write;
    unsigned reads, writes;
};
/* Restrict IO to the controller, timing-bank, PHY, reset and GRF regions
 * used by the first-pass code; this is not a silicon access guarantee. */
static int allowed(const struct ctx *c, uintptr_t a)
{
    if (a & 3)
        return 0;
#if defined(DDR528_BUS_DIAG) && defined(DDR528_DSU_SECURE_DIAG)
    if (c->post_stage == 9)
        return (a >= 0xfe010000UL && a <= 0xfe010044UL) || (a >= 0xfe0100f0UL && a <= 0xfe0100fcUL);
#endif
#ifdef DDR528_MAP_SMOKE
    if (c->map_enabled &&
        ((a >= 0xfd586300UL && a <= 0xfd58631cUL) || (a >= 0xfd587240UL && a <= 0xfd58725cUL) ||
         a == 0xfd59e010UL || a == 0xfd59800cUL))
        return 1;
    if (c->dram_enabled && a >= DDR528_SCRATCH_BASE &&
        a < DDR528_SCRATCH_BASE + DDR528_SCRATCH_SIZE)
        return 1;
#else
    (void)c;
#endif
    if ((a >= 0xfd58a208UL && a <= 0xfd58a214UL) || a == 0xfd8d8110UL || a == 0xfd7c0280UL ||
        a == 0xfd7c0304UL || a == 0xfd7c0594UL)
        return 1;
#if defined(DDR528_BUS_DIAG) && defined(DDR528_LATE_DIAG)
    if (c->post_stage == 8 && a >= 0xfd7c0850UL && a <= 0xfd7c0864UL)
        return 1;
#endif
    for (unsigned ch = 0; ch < 4; ch++)
    {
        uintptr_t b = 0xf7000000UL + ch * 0x1000000UL, p = 0xfe0c0000UL + ch * 0x10000UL,
                  pc = 0xfd800000UL + ch * 0x4000UL;
#if defined(DDR528_BUS_DIAG) && defined(DDR528_LATE_DIAG)
        if (c->post_stage == 8 &&
            a == (ch < 2 ? 0xfd59c000UL : 0xfd59d000UL) + 0x30 * (ch & 1) + 0x1c)
            return 1;
#endif
        if ((a >= b && a <= b + 0x10d04) || (a >= b + 0x20000 && a <= b + 0x20090) ||
            (a >= b + 0x30000 && a <= b + 0x3002c))
            return 1;
        for (unsigned k = 1; k <= 3; k++)
            if (a == b + k * 0x100000UL + 0x804)
                return 1;
        if ((a >= p && a <= p + 0xbf4) || (a >= p + 0xdd0 && a <= p + 0xddc))
            return 1;
        if ((a >= pc && a <= pc + 0x38) || a == pc + 0x300 || a == pc + 0xa00)
            return 1;
#if defined(DDR528_BUS_DIAG) && (defined(DDR528_GRF_DIAG) || defined(DDR528_DSU_GRF_COMPARE))
        if (c->post_stage == 7 &&
            a == (ch < 2 ? 0xfd59c000UL : 0xfd59d000UL) + 0x30 * (ch & 1) + 0x18)
            return 1;
#endif
        if (a == 0xfd7c0000UL + 4 * (0x294 + ch + ch / 2) ||
            a == (ch < 2 ? 0xfd59c000UL : 0xfd59d000UL) + 0x130 + (ch & 1) * 4)
            return 1;
    }
    return 0;
}
/* Always print stage changes. Optional full MMIO trace for localization. */
static void hex32(uint32_t x)
{
    for (int j = 28; j >= 0; j -= 4)
        tx("0123456789ABCDEF"[(x >> j) & 15]);
}
static void trace_stage(const struct ctx *c)
{
    static unsigned old = ~0U, oldch = ~0U;
    unsigned stage = c->post_stage                  ? (0x300U + c->post_stage)
                     : c->second_active             ? (0x200U + (unsigned)c->second.stage)
                     : c->state.stage == P528_FIRST ? (0x100U + (unsigned)c->state.first.stage)
                                                    : (unsigned)c->state.stage;
    unsigned ch = c->post_stage                  ? c->post_ch
                  : c->second_active             ? c->second.ch
                  : c->state.stage == P528_FIRST ? c->state.first.ch
                                                 : c->state.ch;
    if (stage != old || ch != oldch)
    {
        puts1("S ");
        hex32(stage);
        puts1(" CH ");
        hex32(ch);
        puts1("\n");
        old = stage;
        oldch = ch;
        flush();
    }
}
static uint32_t rd(void *v, uintptr_t a)
{
    struct ctx *c = v;
    if (!allowed(c, a))
    {
        val("[DDR528] invalid read ", a);
        stop("STOP\n");
    }
    trace_stage(c);
#ifdef DDR528_COMPACT_TRACE
    unsigned same = c->have && c->last == a;
    if (!same)
    {
        puts1("R ");
        hex32((uint32_t)a);
        puts1("\n");
        flush();
    }
#endif
    uint32_t x = raw(a);
#ifdef DDR528_COMPACT_TRACE
    if (!same || x != c->previous)
    {
        puts1("= ");
        hex32(x);
        puts1("\n");
    }
#endif
    c->last = a;
    c->previous = x;
    c->have = 1;
    c->reads++;
    return x;
}
static void wr(void *v, uintptr_t a, uint32_t x)
{
    struct ctx *c = v;
    if (!c->write_enabled || !allowed(c, a))
        stop("[DDR528] WRITE BLOCKED\n");
#ifdef DDR528_PHY_POST_COMPARE
    if (c->post_stage == 10)
    {
        uintptr_t p = 0xfe0c0000UL + c->post_ch * 0x10000UL;
#ifdef DDR528_PHY_POST_PULSE_ONLY
        if (c->post_ch >= 4 || (a != p + 4 && a != p + 0x10 && a != p + 0x50))
#else
        if (c->post_ch >= 4 ||
            (a != p + 4 && a != p + 0x10 && a != p + 0x50 && a != p + 0xafc && a != p + 0xb4))
#endif
            stop("[PHYPOST] WRITE BLOCKED\n");
    }
#endif
#ifdef DDR528_DSU_GRF_COMPARE
    if (c->post_stage == 7)
    {
        unsigned ok = 0;
        for (unsigned ch = 0; ch < 4; ch++)
            if (a == (ch < 2 ? 0xfd59c000UL : 0xfd59d000UL) + 0x30 * (ch & 1) + 0x18)
                ok = 1;
        if (!ok || x != 0xffff0004U)
            stop("[GRF] COMPARE WRITE BLOCKED\n");
    }
#endif
#if defined(DDR528_BUS_DIAG) && defined(DDR528_DSU_SECURE_DIAG)
    if (c->post_stage == 9 && (a != 0xfe010044UL || (x != 0 && x != 0xffffffffU)))
        stop("[DSU] WRITE BLOCKED\n");
#endif
    trace_stage(c);
#ifdef DDR528_COMPACT_TRACE
    puts1("W ");
    hex32((uint32_t)a);
    tx(' ');
    hex32(x);
    puts1("\n");
    flush();
#endif
    *(volatile uint32_t *)a = x;
    __asm__ volatile("dsb sy" ::: "memory");
#ifdef DDR528_COMPACT_TRACE
    puts1("OK\n");
    flush();
#endif
    c->last = a;
    c->last_write = x;
    c->have = 0;
    c->writes++;
}
#ifdef DDR528_COLD_SIGNATURE
static void stats(const struct ctx *c)
{
    val("MMIO reads ", c->reads);
    val("MMIO writes ", c->writes);
    val("last MMIO address ", c->last);
    val("last read value ", c->previous);
    val("last write value ", c->last_write);
}
#endif
static void delay(void *v, unsigned us)
{
    (void)v;
    uint64_t t = SYS(CNTPCT_EL0);
    for (unsigned j = 0; j < 1000000; j++)
        if (SYS(CNTPCT_EL0) - t >= 24ULL * us)
            return;
    stop("[DDR528] timer stalled\n");
}
#ifdef DDR528_COLD_SIGNATURE
#include DDR528_COLD_SIGNATURE
/* Header must define static const struct cold528_snapshot expected_cold. */
static int matches(const struct cold528_snapshot *s)
{
    if (s->mode != expected_cold.mode || s->sel != expected_cold.sel)
        return 0;
    for (unsigned i = 0; i < 4; i++)
        if (s->reset[i] != expected_cold.reset[i] ||
            s->phy_reset[i] != expected_cold.phy_reset[i] || s->grf[i] != expected_cold.grf[i])
            return 0;
    return 1;
}
#endif
#ifdef DDR528_COLD_SIGNATURE
int cold_mrr_fragment(const struct cold_io *, unsigned, unsigned, unsigned, unsigned, uint8_t *);
/* Fixed-board diagnostic, not a reimplementation of the combined 41b8
 * mask 0x18 call. Use already exercised CA and mode8 helpers separately,
 * validate MRs after CA and again after mode8; stop before system mapping. */
static int check_mrs(const struct cold_io *io, unsigned ch)
{
    static const unsigned mr[] = {5, 8, 12, 14};
    static const uint8_t want[] = {1, 0x12, 0x5c, 0x5c};
    for (unsigned j = 0; j < 4; j++)
    {
        uint8_t v = 0;
        int rc = cold_mrr_fragment(io, ch, 1, mr[j], 1000, &v);
        val("MR ", mr[j]);
        val("value ", v);
        val("MR rc ", (uint32_t)rc);
        if (rc)
            return rc;
        if (j && v != want[j])
            return -7; /* MR5 logged, not assumed identical on all channels */
    }
    return 0;
}
#ifdef DDR528_PHY_POST_COMPARE
/* v1.18 aa14..aa3c and aa78..aab0, fixed 528 MHz LPDDR4X.
 * 3af4 exits at 3d64 when frequency <=1599 and x4=x5=0.
 * 6da4 is not reproduced. Only this measured-state experiment. */
static int phy_post_compare(const struct cold_io *io, unsigned ch)
{
    uintptr_t p = 0xfe0c0000UL + ch * 0x10000UL;
    uint32_t a = io->read(io->ctx, p + 4), b = io->read(io->ctx, p + 0x10);
    uint32_t ready = io->read(io->ctx, p + 0xb4), old = io->read(io->ctx, p + 0xafc);
    val("[PHYPOST] CH ", ch);
    val("[PHYPOST] B4 before ", ready);
    val("[PHYPOST] AFC before ", old);
    if (a != 0x489606e0U || b != 0xfc7f9000U || (ready & 0xfffff800U) != 0x5dfc0000U ||
        (ready & 0x7ffU) < 0x1f0U || (ready & 0x7ffU) > 0x210U)
        return -1;
    io->write(io->ctx, p + 4, a | 0x20);
    io->write(io->ctx, p + 0x10, b | 0x200);
    uint32_t x = io->read(io->ctx, p + 0x50);
    io->write(io->ctx, p + 0x50, x | 0x01000000);
    io->delay_us(io->ctx, 1);
    x = io->read(io->ctx, p + 0x50);
    io->write(io->ctx, p + 0x50, x & ~0x01000000U);
    x = io->read(io->ctx, p + 0x10);
    io->write(io->ctx, p + 0x10, x & ~0x200U);
    ready = io->read(io->ctx, p + 0xb4);
    if ((ready & 0xfffff800U) != 0x5dfc0000U)
        return -2;
#ifdef DDR528_PHY_POST_PULSE_ONLY
    x = io->read(io->ctx, p + 0xafc);
    val("[PHYPOST] PULSE ONLY; AFC unchanged ", x);
    val("[PHYPOST] B4 after ", ready);
    return x == old ? 0 : -3;
#else
    uint32_t want = (io->read(io->ctx, p + 0xafc) & 0xfffff800U) | (ready >> 21);
    io->write(io->ctx, p + 0xafc, want);
    x = io->read(io->ctx, p + 0xb4);
    io->write(io->ctx, p + 0xb4, x | 0x20000U);
    x = io->read(io->ctx, p + 0xb4);
    io->write(io->ctx, p + 0xb4, x & ~0x20000U);
    x = io->read(io->ctx, p + 0xafc);
    val("[PHYPOST] AFC expected ", want);
    val("[PHYPOST] AFC actual ", x);
    val("[PHYPOST] B4 after ", io->read(io->ctx, p + 0xb4));
    return x == want ? 0 : -3;
#endif
}
#endif
static void post_second(const struct cold_io *io, struct ctx *c)
{
    unsigned mask = 0;
    for (unsigned ch = 0; ch < 4; ch++)
    {
        struct cold_ca_result ca = {0};
        struct cold_mode8_result m8 = {0};
        int rc;
        c->post_ch = ch;
        c->post_stage = 1;
        val("[POST] CH ", ch);
#ifdef DDR528_COMBINED18_DIAG
        puts1("[POST] COMBINED18 v1; hold shared CA state through MODE8\n");
        flush();
        rc = cold_train528_ca_hold(io, ch, 1000, &ca);
#else
        rc = cold_train528_ca(io, ch, 1000, &ca);
#endif
        if (!rc)
        {
            val("[POST] CA passing ", ca.passing);
            val("[POST] CA selected ", ca.selected);
            val("[POST] CA DFI ", ca.dfi);
#ifndef DDR528_COMBINED18_DIAG
            c->post_stage = 2;
            rc = check_mrs(io, ch);
#endif
        }
        if (!rc)
        {
            c->post_stage = 3;
#ifdef DDR528_COMBINED18_DIAG
            rc = cold_train528_mode8_held(io, ch, 1000, &m8);
#else
            rc = cold_train528_mode8(io, ch, 1000, &m8);
#endif
        }
        if (!rc)
        {
            val("[POST] mode8 period ", m8.period);
#ifdef DDR528_DSU_REPEAT_DIAG
            for (unsigned j = 0; j < 10; j++)
            {
                val("[POST] mode8 sample ", j);
                val("[POST] mode8 raw ", m8.raw[j]);
                val("[POST] mode8 fine ", m8.fine[j]);
            }
            val("[POST] mode8 coarse lo ", m8.coarse_lo);
            val("[POST] mode8 coarse hi ", m8.coarse_hi);
#endif
            c->post_stage = 4;
            rc = check_mrs(io, ch);
        }
        if (rc)
        {
            val("[POST] rc ", (uint32_t)rc);
            val("[POST] stage ", c->post_stage);
            val("[POST] channel ", ch);
            stats(c);
            stop("[POST] FAIL; cold reset required\n");
        }
#ifdef DDR528_PHY_POST_COMPARE
        c->post_stage = 10;
        rc = phy_post_compare(io, ch);
        val("[PHYPOST] rc ", (uint32_t)rc);
        if (rc)
            stop("[PHYPOST] FAIL; cold reset required\n");
#endif
        mask |= 1U << ch;
        val("[POST] passed mask ", mask);
    }
    stats(c);
#ifdef DDR528_MAP_SMOKE
    puts1("[DDR528] POST SECOND CA/MODE8 DIAG PASS; experimental mapping follows\n");
    flush();
    if (mask != 15)
        stop("[MAP] incomplete training mask; REFUSE\n");
    struct map528_result r;
    int rc;
    c->post_ch = 4;
    c->post_stage = 5;
    c->map_enabled = 1;
    puts1("[MAP] publish fixed four-channel map; no DRAM yet\n");
    flush();
    rc = map528_publish(io, &c->state, &c->second, mask, &r);
    val("[MAP] rc ", (uint32_t)rc);
    val("[MAP] step ", r.step);
    if (rc)
    {
        val("address ", r.addr);
        val("expected ", r.expected);
        val("actual ", r.actual);
        stats(c);
        stop("[MAP] FAIL; cold reset required\n");
    }
    puts1("[MAP] primary/mirror and sideband checks PASS\n");
    flush();
    c->map_enabled = 0;
    c->post_stage = 6;
#ifdef DDR528_BUS_DIAG
    puts1("[BUS] INDEPENDENT COLD; snapshot after map, no DDR stores\n");
    val("SCTLR_EL3 ", SYS(SCTLR_EL3));
    val("SCR_EL3 ", SYS(SCR_EL3));
#if defined(DDR528_DSU_SECURE_DIAG)
    if (bus_snapshot())
        stop("[DSU] baseline read OK; no change\n");
#ifdef DDR528_DSU_GRF_COMPARE
    puts1("[GRF] COMPARE v1; apply decoded latency only before repeat test\n");
    flush();
    c->post_stage = 7;
    rc = post528_grf(io, mask);
    val("[GRF] compare rc ", (uint32_t)rc);
    if (rc)
        stop("[GRF] COMPARE FAIL; cold reset required\n");
    for (unsigned ch = 0; ch < 4; ch++)
    {
        val("[GRF] compare channel ", ch);
        val("[GRF] compare latency ",
            rd(c, (ch < 2 ? 0xfd59c000UL : 0xfd59d000UL) + 0x30 * (ch & 1) + 0x18) & 0xffffU);
    }
    flush();
#endif
#ifdef DDR528_DSU_PATTERN_DIAG
    puts1("[DSU] guarded EL3 4KiB pattern diagnostic; destructive scratch only\n");
    flush();
#else
    puts1("[DSU] isolated EL3 secure-master read diagnostic; no DRAM stores\n");
    flush();
#endif
    c->post_stage = 9;
    rc = post528_dsu_secure(io, mask, dsu_probe);
    val("[DSU] rc ", (uint32_t)rc);
    if (rc < 0)
        stop("[DSU] guard/readback/restore failed; cold reset required\n");
    __asm__ volatile("dsb sy; isb" ::: "memory");
    puts1("[DSU] original permission restored\n");
    flush();
#ifdef DDR528_DSU_PATTERN_DIAG
#ifdef DDR528_DSU_REPEAT_DIAG
    if (rc == 1)
        stop("[DDR528] REPEAT DIAG PASS; sampled reads only; cold reset required\n");
    stop("[DDR528] REPEAT DIAG FAIL; cold reset required\n");
#else
    if (rc == 1)
        stop("[DDR528] 4KiB PATTERN PASS; cold reset required\n");
    stop("[DDR528] 4KiB PATTERN FAIL; cold reset required\n");
#endif
#else
    if (rc == 1)
        stop("[DSU] READ returned; data not validated; cold reset required\n");
    stop("[DSU] STILL ABORT; cold reset required\n");
#endif
#elif defined(DDR528_LATE_DIAG)
    if (bus_snapshot())
        stop("[LATE] baseline read OK; no change\n");
    puts1("[LATE] baseline abort; guarded ce24 experiment\n");
    flush();
    c->post_stage = 8;
    rc = post528_late(io, mask);
    val("[LATE] rc ", (uint32_t)rc);
    if (rc)
        stop("[LATE] gate/readback failed; cold reset required\n");
    c->post_stage = 6;
    puts1("[LATE] 18 writes checked; second snapshot, no DDR stores\n");
    flush();
    if (bus_snapshot())
        stop("[LATE] READ returned; data not validated\n");
    stop("[LATE] STILL ABORT; cold reset required\n");
#elif defined(DDR528_GRF_DIAG)
    if (bus_snapshot())
        stop("[BUS] baseline read OK; no GRF change\n");
    puts1("[GRF] baseline abort; apply calculated latency only\n");
    flush();
    c->post_stage = 7;
    rc = post528_grf(io, mask);
    val("[GRF] rc ", (uint32_t)rc);
    if (rc)
        stop("[GRF] gate failed; cold reset required\n");
    for (unsigned ch = 0; ch < 4; ch++)
        bus_reg((ch < 2 ? 0xfd59c000UL : 0xfd59d000UL) + 0x30 * (ch & 1) + 0x18);
    puts1("[GRF] read retry; no DDR stores\n");
    flush();
    if (bus_reg(DDR528_SCRATCH_BASE))
        stop("[GRF] READ OK; data not validated\n");
    stop("[GRF] STILL ABORT; cold reset required\n");
#else
    bus_snapshot();
    stop("[BUS] independent reference complete\n");
#endif
#else
    val("[RAM] scratch start ", DDR528_SCRATCH_BASE);
    val("[RAM] bytes ", DDR528_SCRATCH_SIZE);
    puts1("[RAM] destructive scratch experiment; first write follows\n");
    flush();
    c->dram_enabled = 1;
    rc = map528_smoke(io, &r);
    c->dram_enabled = 0;
    val("[RAM] rc ", (uint32_t)rc);
    val("[RAM] step ", r.step);
    if (rc)
    {
        val("address ", r.addr);
        val("expected ", r.expected);
        val("actual ", r.actual);
        stop("[RAM] FAIL; cold reset required\n");
    }
    stop("[DDR528] 4KiB DDR SCRATCH PASS; NO FULL TRAINING / NO DDR EXEC\n");
#endif
#else
    stop("[DDR528] POST SECOND CA/MODE8 DIAG PASS; NO SYSTEM MAP / NO DRAM ACCESS\n");
#endif
}
#endif
#if defined(DDR528_COLD_SIGNATURE) && defined(DDR528_MR14_DIAG)
/* Diagnostic only after a completed CA and successful but rejected MR14.
 * MRR issues controller commands, never MRW or DRAM address accesses.
 * Stop at the first timeout; never resume initialization. */
int cold_mrr_fragment(const struct cold_io *, unsigned, unsigned, unsigned, unsigned, uint8_t *);
static void mr14_diag(const struct cold_io *io, const struct probe528_result *r)
{
    static const unsigned mrs[] = {14, 12, 5, 8, 14, 12, 14};
    puts1("[DDR528] MR14 DIAG; CH0 rank selector 1; no MRW\n");
    val("CA passing ", r->channel[0].ca.passing);
    val("CA selected ", r->channel[0].ca.selected);
    val("CA DFI ", r->channel[0].ca.dfi);
    for (unsigned j = 0; j < sizeof(mrs) / sizeof(mrs[0]); j++)
    {
        uint8_t v = 0;
        val("MR index ", mrs[j]);
        int rc = cold_mrr_fragment(io, 0, 1, mrs[j], 1000, &v);
        val("MR read rc ", (uint32_t)rc);
        if (rc)
            stop("[DDR528] MR14 DIAG timeout; cold reset required\n");
        val("MR value ", v);
    }
    stop("[DDR528] MR14 DIAG complete; original rejection retained; cold reset required\n");
}
#endif
void ddr528_live_main(void)
{
    puts1("[DDR528 SECOND LIVE] standalone SRAM; USB must be halted by Monitor run\n");
#ifdef DDR528_COMPACT_TRACE
    puts1("[DDR528] compact trace v1; W then OK\n");
#else
    puts1("[DDR528] stage-only trace; define DDR528_COMPACT_TRACE for MMIO\n");
#endif
    puts1("[DDR528] S 0x100+first, probe stage, 0x200+second, 0x300+post\n");
    if (SYS(CurrentEL) != 12 || (SYS(SCTLR_EL3) & 5) || SYS(CNTFRQ_EL0) != 24000000)
        stop("[DDR528] unsafe CPU context\n");
    delay(0, 1);
    struct ctx c = {0};
    struct cold_io io = {&c, rd, wr, delay};
    struct cold528_snapshot snap;
    if (cold528_snapshot(&io, &snap))
    {
        val("[DDR528] faults ", snap.faults);
        stop("[DDR528] REFUSE; cold reset required\n");
    }
#ifndef DDR528_COLD_SIGNATURE
    stop("[DDR528] LOCKED; no reviewed fresh-cold signature\n");
#else
    if (!matches(&snap))
        stop("[DDR528] signature mismatch; REFUSE\n");
    /* Explicit cold power-cycle is still required: matching registers do not prove it. */
    c.write_enabled = 1;
    int rc = cold_probe528(&io, 1000, &c.state);
    val("[DDR528] rc ", (uint32_t)rc);
    val("first stage ", c.state.first.stage);
    val("first channel ", c.state.first.ch);
    val("probe stage ", c.state.stage);
    val("probe channel ", c.state.ch);
    val("candidate mask ", c.state.candidate_mask);
#ifdef DDR528_MR14_DIAG
    if (rc == -5 && c.state.stage == P528_MR14_CHECK && c.state.ch == 0)
        mr14_diag(&io, &c.state);
#endif
    for (unsigned ch = 0; ch < 4; ch++)
    {
        if (!(c.state.candidate_mask & (1U << ch)))
            continue;
        struct probe528_channel *r = &c.state.channel[ch];
        val("CH ", ch);
        val("CA passing ", r->ca.passing);
        val("CA selected ", r->ca.selected);
        val("CA DFI ", r->ca.dfi);
        val("mode8 period ", r->mode8.period);
        val("MR8 rank0 ", r->mr.mr8_rank0);
        val("rank comparisons ", r->compared);
        for (unsigned j = 0; j < 12; j++)
        {
            val("geometry index ", j);
            val("geometry value ", r->geometry.g[j]);
        }
    }
    if (rc)
    {
        stats(&c);
        stop("[DDR528] PROBE FAIL; cold reset required\n");
    }
    puts1("[DDR528] first probe complete; starting guarded second pass\n");
    flush();
    c.second_active = 1;
    c.have = 0;
    rc = cold_second528(&io, 1000, &c.state, &c.second);
    val("[DDR528] second rc ", (uint32_t)rc);
    val("second stage ", c.second.stage);
    val("second channel ", c.second.ch);
    if (rc)
    {
        stats(&c);
        stop("[DDR528] SECOND FAIL; cold reset required\n");
    }
    /* Read back only the controller/PHY registers already used in both
     * passes. No global system-map writes or accesses to DRAM addresses. */
    unsigned bad = 0;
    for (unsigned ch = 0; ch < 4; ch++)
    {
        uintptr_t b = 0xf7000000UL + ch * 0x1000000UL, p = 0xfe0c0000UL + ch * 0x10000UL;
        val("second CH ", ch);
        uint32_t mstr = rd(&c, b + 0x10000), stat = rd(&c, b + 0x10014);
        uint32_t map0 = rd(&c, b + 0x30004), map1c = rd(&c, b + 0x3001c);
        uint32_t dfist = rd(&c, b + 0x10514), phy4 = rd(&c, p + 4), ready = rd(&c, p + 0xb4);
        val("MSTR ", mstr);
        val("STAT ", stat);
        val("MAP0 ", map0);
        val("MAP1C ", map1c);
        val("DFISTAT ", dfist);
        val("PHY4 ", phy4);
        val("PHYREADY ", ready);
        if (((mstr >> 24) & 3) != 1 || (stat & 7) != 1 || map0 != 0x0000003f ||
            map1c != 0x1f1f0707 || !(dfist & 1) || (phy4 & 0x30000000) || !(ready & 0x40000))
            bad |= 1U << ch;
    }
    val("second readback faults ", bad);
    if (bad)
    {
        stats(&c);
        stop("[DDR528] SECOND READBACK MISMATCH; cold reset required\n");
    }
    puts1("[DDR528] second pass readback PASS; post-second diagnostic\n");
    flush();
    post_second(&io, &c);
#endif
}

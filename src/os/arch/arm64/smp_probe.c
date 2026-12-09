#include <stdint.h>
#include "smp_probe.h"
#include "smp_pool.h"
#include "log/log.h"
#include "arch/arm64/cpu.h"
#include "shell/shell.h"
#include "loader_mmu_layout.h"
#include "loader_memory_map.h"

/* RK3588 PMU/GRF/CRU offsets from Rockchip's upstream TF-A platform.
 * smp_info is read-only; smp_start is an explicit one-shot lab operation. */
#define PMU2_CPU_AUTO_PWR(n) (0xfd8d8010UL + 4UL * (n))
#define PMU2_CLUSTER_ST      0xfd8d8080UL
#define SYSGRF_SOC_STATUS3   0xfd58c38cUL
#define BIGCORE0_RST_CON0    0xfd810a00UL
#define BIGCORE1_RST_CON0    0xfd812a00UL
#define ROM_MAILBOX_MAGIC    0xff000004UL
#define ROM_MAILBOX_ENTRY    0xff000008UL
#define PMU0SGRF_SOC_CON2    0xfd580008UL

static uint32_t read32(uintptr_t addr)
{
    return *(volatile const uint32_t *)addr;
}

void smp_info(void)
{
    uint64_t el, mpidr, midr, sctlr;
    __asm__ volatile("mrs %0, CurrentEL; mrs %1, MPIDR_EL1; mrs %2, MIDR_EL1"
                     : "=r"(el), "=r"(mpidr), "=r"(midr));
    os_log_val("SMP CurrentEL ", el >> 2);
    os_log_val("SMP MPIDR_EL1 ", mpidr);
    os_log_val("SMP MIDR_EL1 ", midr);
    if (el != 12) {
        os_log_msg("SMP probe refused: not EL3\n");
        return;
    }
    __asm__ volatile("mrs %0, SCTLR_EL3" : "=r"(sctlr));
    os_log_val("SMP SCTLR_EL3 ", sctlr);
    if (sctlr & 5u) {
        os_log_msg("SMP probe refused: MMU or DCache enabled\n");
        return;
    }
    __asm__ volatile("dsb sy" ::: "memory");
    uint32_t pd = read32(PMU2_CLUSTER_ST);
    uint32_t st = read32(SYSGRF_SOC_STATUS3);
    os_log_val("SMP PMU2_CLUSTER_ST ", pd);
    os_log_val("SMP SYSGRF_SOC_STATUS3 ", st);
    os_log_val("SMP BIGCORE0_RST_CON0 ", read32(BIGCORE0_RST_CON0));
    os_log_val("SMP BIGCORE1_RST_CON0 ", read32(BIGCORE1_RST_CON0));
    os_log_val("SMP PMU0SGRF_SOC_CON2 ", read32(PMU0SGRF_SOC_CON2));
    os_log_val("SMP ROM_MAILBOX_MAGIC ", read32(ROM_MAILBOX_MAGIC));
    os_log_val("SMP ROM_MAILBOX_ENTRY ", read32(ROM_MAILBOX_ENTRY));
    for (unsigned i = 0; i < 8; ++i) {
        os_log_dec("SMP CPU ", i, i < 4 ? " A55" : " A76");
        os_log_dec("  PD_DOWN ", (pd >> i) & 1u, "");
        os_log_dec("  WFE ", (st >> i) & 1u, "");
        os_log_dec("  WFI ", (st >> (i + 8)) & 1u, "");
        os_log_val("  AUTO_PWR_CON ", read32(PMU2_CPU_AUTO_PWR(i)));
    }
    os_log_msg("SMP snapshot complete (read-only; not online test)\n");
}

/* ABI shared with smp_secondary.S: 64 bytes per CPU, no shared stack. */
struct smp_slot {
    uint64_t mpidr, midr, el, sctlr, result;
    uint32_t ready;
    uint32_t reserved[5];
};
_Static_assert(sizeof(struct smp_slot) == 64, "SMP slot size");
_Static_assert(__builtin_offsetof(struct smp_slot, ready) == 40, "SMP slot ready");
volatile struct smp_slot smp_slots[8] __attribute__((aligned(64)));
extern void smp_secondary_entry(void);
static unsigned attempted;
/* Separate worker mailbox: request written by CPU0, done by its worker.
 * M=C=0 on every CPU; barriers order payload and sequence publication.
 * A timeout poisons the experiment until physical reset. */
struct smp_work_slot {
    uint32_t request, done;
    uint64_t sum, begin, end;
    uint32_t iterations, mode;
    uint64_t outer_sp, local_addr, inner_sp;
};
_Static_assert(sizeof(struct smp_work_slot) == 64, "SMP work slot size");
_Static_assert(__builtin_offsetof(struct smp_work_slot, done) == 4, "SMP work done");
_Static_assert(__builtin_offsetof(struct smp_work_slot, sum) == 8, "SMP work sum");
_Static_assert(__builtin_offsetof(struct smp_work_slot, begin) == 16, "SMP work begin");
_Static_assert(__builtin_offsetof(struct smp_work_slot, end) == 24, "SMP work end");
_Static_assert(__builtin_offsetof(struct smp_work_slot, iterations) == 32, "SMP work iterations");
_Static_assert(__builtin_offsetof(struct smp_work_slot, mode) == 36, "SMP work mode");
_Static_assert(__builtin_offsetof(struct smp_work_slot, outer_sp) == 40, "SMP stack ABI");
_Static_assert(__builtin_offsetof(struct smp_work_slot, local_addr) == 48, "SMP stack ABI");
_Static_assert(__builtin_offsetof(struct smp_work_slot, inner_sp) == 56, "SMP stack ABI");
volatile struct smp_work_slot smp_work_slots[8] __attribute__((aligned(64)));
/* Private secondary stacks in BSS, covered by existing linker bounds.
 * 64-byte guard at each end; initial SP below the top guard. */
#define SMP_STACK_BYTES 4096u
#define SMP_STACK_WORDS (SMP_STACK_BYTES / sizeof(uint64_t))
#define SMP_STACK_GUARD 8u
#define SMP_GUARD_VALUE 0x535441434b475244ULL
volatile uint64_t smp_stacks[8][SMP_STACK_WORDS] __attribute__((aligned(4096)));

static int stack_guards_ok(unsigned cpu)
{
    for (unsigned j = 0; j < SMP_STACK_GUARD; ++j)
        if (smp_stacks[cpu][j] != (SMP_GUARD_VALUE ^ cpu ^ j) ||
            smp_stacks[cpu][SMP_STACK_WORDS - 1u - j] != (SMP_GUARD_VALUE ^ cpu ^ j))
            return 0;
    return 1;
}

static uint64_t __attribute__((noinline)) smp_c_inner(unsigned cpu,
                                                    const volatile uint64_t *v,
                                                    unsigned count)
{
    volatile uint64_t accum = 0;
    uintptr_t sp;
    __asm__ volatile("mov %0, sp" : "=r"(sp));
    smp_work_slots[cpu].inner_sp = sp;
    for (unsigned i = 0; i < count; ++i)
        accum += v[i];
    return accum;
}

uint64_t __attribute__((noinline, used, externally_visible))
smp_work_c(uint64_t cpu, uint64_t iterations)
{
    volatile uint64_t values[16];
    uintptr_t sp;
    __asm__ volatile("mov %0, sp" : "=r"(sp));
    smp_work_slots[cpu].outer_sp = sp;
    smp_work_slots[cpu].local_addr = (uintptr_t)&values[0];
    uint64_t sum = 0;
    for (uint64_t first = 1; first <= iterations; first += 16) {
        unsigned count = iterations - first + 1u < 16u ?
                         (unsigned)(iterations - first + 1u) : 16u;
        for (unsigned i = 0; i < count; ++i)
            values[i] = first + i + cpu;
        sum += smp_c_inner((unsigned)cpu, values, count);
    }
    return sum;
}

/* Registered task 3: sum of squares of (i + cpu), i=1..n.
 * Deliberately bounded by the CPU0 dispatcher. No device access. */
uint64_t __attribute__((noinline, used, externally_visible))
smp_work_square(uint64_t cpu, uint64_t n)
{
    volatile uint64_t sum = 0;
    for (uint64_t i = 1; i <= n; ++i) {
        uint64_t v = i + cpu;
        sum += v * v;
    }
    return sum;
}

/* Temporary per-core EL3 translation test. CPU0 prepares the immutable
 * page tables and distinct cache-line-sized scratch slots before dispatch.
 * No worker accesses the devices or another core's scratch. DCache stays off.
 * The existing assembly probe restores its local translation registers. */
extern int loader_mmu_probe(uint64_t tables, uint64_t scratch, uint64_t result[10],
                            uint64_t tcr, uint64_t mair, unsigned mode);
#define SMP_MMU_PATTERN 0x534d504d4d553000ULL
#define SMP_MMU_STRIDE 64u
_Static_assert(8u * SMP_MMU_STRIDE <= LM_MMU_PAGE, "SMP MMU scratch bounds");

uint64_t __attribute__((noinline, used, externally_visible))
smp_work_mmu(uint64_t cpu, uint64_t unused)
{
    (void)unused;
    uint64_t before, after, daif, mmfr, spsel;
    __asm__ volatile("mrs %0,sctlr_el3; mrs %1,daif; mrs %2,id_aa64mmfr0_el1; mrs %3,spsel"
                     : "=r"(before), "=r"(daif), "=r"(mmfr), "=r"(spsel));
    if ((before & ((1u << 25) | (1u << 19) | (1u << 12) | 5u)) ||
        (daif & 0x3c0u) != 0x3c0u || spsel != 1u ||
        ((mmfr >> 28) & 15u) == 15u)
        return 0;
    uintptr_t addr = LM_MMU_TEST_BASE + cpu * SMP_MMU_STRIDE;
    volatile const uint64_t *scratch = (volatile const uint64_t *)addr;
    uint64_t result[10] = {0};
    int ok = loader_mmu_probe(LM_MMU_TABLE_BASE, addr, result,
                              LM_MMU_TCR, LM_MMU_MAIR, 0);
    __asm__ volatile("mrs %0,sctlr_el3" : "=r"(after));
    /* Reuse diagnostic words only in mode 4, after translation is restored. */
    smp_work_slots[cpu].outer_sp = result[0];
    smp_work_slots[cpu].local_addr = after;
    smp_work_slots[cpu].inner_sp = result[4];
    const uint64_t pa_mask = 0x0000fffffffff000ULL;
    return ok && before == after &&
           !(result[0] & 1u) && (result[0] & pa_mask) == LM_MMU_TEST_BASE &&
           (result[0] >> 56) == 0x44u &&
           !(result[1] & 1u) && (result[1] & pa_mask) == 0xfeb50000ULL &&
           (result[2] & 1u) &&
           result[3] == (SMP_MMU_PATTERN ^ cpu) &&
           *scratch == ~(SMP_MMU_PATTERN ^ cpu);
}

/* Mode 5: one shared WBWA counter in the existing dedicated cache block.
 * Rendezvous flags are Normal NC, distinct from the cacheable counter.
 * All participating cores map the counter identically before accessing it. */
#define SMP_ATOMIC_ADDR LM_CACHE_TEST_BASE
#define SMP_ATOMIC_GATE (LM_MMU_TEST_BASE + 512u)
#define SMP_ATOMIC_N 256u
_Static_assert(512u + 8u * sizeof(uint64_t) <= LM_MMU_PAGE, "SMP gate bounds");
static uint64_t atomic_start;

static uint64_t smp_work_shared(uint64_t cpu, uint64_t n, unsigned kind)
{
    uint64_t before, after, daif, mmfr, spsel;
    __asm__ volatile("mrs %0,sctlr_el3; mrs %1,daif; mrs %2,id_aa64mmfr0_el1; mrs %3,spsel"
                     : "=r"(before), "=r"(daif), "=r"(mmfr), "=r"(spsel));
    uint64_t ctr;
    __asm__ volatile("mrs %0,ctr_el0" : "=r"(ctr));
    if (n != (kind == 2u ? 1u : SMP_ATOMIC_N) || ((ctr >> 16) & 15u) != 4u ||
        (before & ((1u << 25) | (1u << 19) | (1u << 12) | 5u)) ||
        (daif & 0x3c0u) != 0x3c0u || spsel != 1u ||
        ((mmfr >> 28) & 15u) == 15u)
        return 0;
    uint64_t result[10] = {0};
    result[8] = SMP_ATOMIC_GATE;
    result[9] = atomic_start;
    int ok = loader_mmu_probe(LM_MMU_TABLE_BASE, SMP_ATOMIC_ADDR, result,
                              LM_MMU_TCR, LM_MMU_MAIR, 4u + kind);
    __asm__ volatile("mrs %0,sctlr_el3" : "=r"(after));
    smp_work_slots[cpu].outer_sp = result[0];
    smp_work_slots[cpu].local_addr = result[6];
    smp_work_slots[cpu].inner_sp = result[4];
    return ok && before == after && !(result[0] & 1u) &&
           (result[0] & 0x0000fffffffff000ULL) == SMP_ATOMIC_ADDR &&
           (result[0] >> 56) == 0xffu &&
           (kind == 2u ? result[7] > 0 && result[7] <= SMP_POOL_JOBS : result[7] == n) ? n : 0;
}

uint64_t __attribute__((noinline, used, externally_visible))
smp_work_atomic(uint64_t cpu, uint64_t n)
{
    return smp_work_shared(cpu, n, 0);
}

uint64_t __attribute__((noinline, used, externally_visible))
smp_work_lock(uint64_t cpu, uint64_t n)
{
    return smp_work_shared(cpu, n, 1);
}

uint64_t __attribute__((noinline, used, externally_visible))
smp_work_pool(uint64_t cpu, uint64_t n)
{
    return smp_work_shared(cpu, n, 2);
}

/* Read-only GICv3 CPU interface snapshot. Do not read IAR: that
 * acknowledges an interrupt. Do not enable SRE or change routing. */
struct smp_gic_cpu {
    uint64_t mpidr, pfr0, sre, daif, scr, vbar;
    uint64_t ctlr, pmr, igrpen0, igrpen1;
};
static volatile struct smp_gic_cpu gic_cpu[8];

uint64_t __attribute__((noinline, used, externally_visible))
smp_work_gic(uint64_t cpu, uint64_t unused)
{
    (void)unused;
    uint64_t mpidr, pfr, sre, daif, scr, vbar;
    __asm__ volatile("mrs %0,mpidr_el1; mrs %1,id_aa64pfr0_el1; mrs %2,daif;"
                     "mrs %3,scr_el3; mrs %4,vbar_el3"
                     : "=r"(mpidr), "=r"(pfr), "=r"(daif), "=r"(scr), "=r"(vbar));
    volatile struct smp_gic_cpu *p = &gic_cpu[cpu];
    p->mpidr = mpidr;
    p->pfr0 = pfr;
    p->daif = daif;
    p->scr = scr;
    p->vbar = vbar;
    if (!((pfr >> 24) & 15u))
        return 0;
    __asm__ volatile("mrs %0,icc_sre_el3" : "=r"(sre));
    p->sre = sre;
    p->ctlr = p->pmr = p->igrpen0 = p->igrpen1 = 0;
    if (sre & 1u) {
        uint64_t ctlr, pmr, en0, en1;
        __asm__ volatile("mrs %0,icc_ctlr_el3; mrs %1,icc_pmr_el1;"
                         "mrs %2,icc_igrpen0_el1; mrs %3,icc_igrpen1_el3"
                         : "=r"(ctlr), "=r"(pmr), "=r"(en0), "=r"(en1));
        p->ctlr = ctlr;
        p->pmr = pmr;
        p->igrpen0 = en0;
        p->igrpen1 = en1;
    }
    return (mpidr & 0xffffffu) == (cpu << 8) ? 1u : 0;
}

static int stack_result_ok(unsigned cpu)
{
    uintptr_t lo = (uintptr_t)&smp_stacks[cpu][SMP_STACK_GUARD];
    uintptr_t hi = (uintptr_t)&smp_stacks[cpu][SMP_STACK_WORDS - SMP_STACK_GUARD];
    uint64_t outer = smp_work_slots[cpu].outer_sp;
    uint64_t inner = smp_work_slots[cpu].inner_sp;
    uint64_t local = smp_work_slots[cpu].local_addr;
    return stack_guards_ok(cpu) && !(outer & 15u) && !(inner & 15u) &&
           inner >= lo && inner < outer && outer < hi &&
           local >= outer && local <= hi - 16u * sizeof(uint64_t);
}
extern uint64_t smp_work_sum(uint64_t cpu, uint64_t iterations);
extern uint64_t smp_work_sum_cached(uint64_t cpu, uint64_t iterations);
static uint32_t generation;
/* Last sequence issued to each core; unselected mailboxes remain unchanged. */
static uint32_t issued[8];
static unsigned work_failed;
static unsigned async_active;

int smp_experiment_active(void)
{
    return attempted != 0;
}

static void write32(uintptr_t addr, uint32_t v)
{
    *(volatile uint32_t *)addr = v;
}

static unsigned online_mask(void)
{
    unsigned mask = 1;
    for (unsigned i = 1; i < 8; ++i)
        if (smp_slots[i].ready == 0x534d5031u)
            mask |= 1u << i;
    return mask;
}

void smp_status(void)
{
    unsigned mask = online_mask();
    os_log_val("SMP online mask ", mask);
    for (unsigned i = 1; i < 8; ++i) {
        if (!(mask & (1u << i)))
            continue;
        barrier();
        os_log_dec("SMP secondary CPU ", i, "");
        os_log_val("  MPIDR ", smp_slots[i].mpidr);
        os_log_val("  MIDR ", smp_slots[i].midr);
        os_log_val("  CurrentEL ", smp_slots[i].el);
        os_log_val("  SCTLR ", smp_slots[i].sctlr);
        os_log_val("  SUM ", smp_slots[i].result);
        os_log_msg(smp_slots[i].result == (524800u + 1024u * i) &&
                   (smp_slots[i].mpidr & 0xffffffu) == (i << 8) &&
                   smp_slots[i].el == 3 ? "  EXEC PASS\n" : "  EXEC FAIL\n");
    }
}

/* The TF-A cold path releases both big-core reset groups, waits for WFE,
 * publishes a 32-bit entry at SRAM+8, then the magic at SRAM+4 and SEV.
 * We never power-cycle CPUs or change the global reset mapping here.
 * After any write, require physical reset before repeating or hot-jumping. */
void smp_start(void)
{
    uint64_t mpidr;
    __asm__ volatile("mrs %0, mpidr_el1" : "=r"(mpidr));
    uintptr_t entry = (uintptr_t)smp_secondary_entry;
    if (attempted || !app_cpu_ok() || (mpidr & 0xffffffu) ||
        entry > UINT32_MAX || (entry & 3u) ||
        (read32(PMU2_CLUSTER_ST) & 0xffu) ||
        (read32(PMU0SGRF_SOC_CON2) & 3u) ||
        (read32(SYSGRF_SOC_STATUS3) & 0xeu) != 0xeu ||
        (read32(BIGCORE0_RST_CON0) & 0x330u) != 0x330u ||
        (read32(BIGCORE1_RST_CON0) & 0x330u) != 0x330u ||
        read32(ROM_MAILBOX_MAGIC) == 0xdeadbeafu) {
        os_log_msg("SMP start refused: not validated cold state; power cycle\n");
        return;
    }
    for (unsigned i = 0; i < 8; ++i)
        if (read32(PMU2_CPU_AUTO_PWR(i)) & 0xfu) {
            os_log_msg("SMP start refused: auto power control active\n");
            return;
        }
    attempted = 1;
    for (unsigned cpu = 1; cpu < 8; ++cpu)
        for (unsigned j = 0; j < SMP_STACK_GUARD; ++j) {
            smp_stacks[cpu][j] = SMP_GUARD_VALUE ^ cpu ^ j;
            smp_stacks[cpu][SMP_STACK_WORDS - 1u - j] = SMP_GUARD_VALUE ^ cpu ^ j;
        }
    barrier();
    os_log_val("SMP secondary entry ", entry);
    write32(BIGCORE0_RST_CON0, 0x03300000u);
    write32(BIGCORE1_RST_CON0, 0x03300000u);
    barrier();
    uint32_t state = 0;
    uint64_t start = ticks();
    for (unsigned i = 0; i < 2000000u; ++i) {
        state = read32(SYSGRF_SOC_STATUS3);
        if ((state & 0xfeu) == 0xfeu || ticks() - start >= 2400000u)
            break;
    }
    os_log_val("SMP WFE after reset release ", state);
    os_log_val("SMP BIGCORE0 reset after ", read32(BIGCORE0_RST_CON0));
    os_log_val("SMP BIGCORE1 reset after ", read32(BIGCORE1_RST_CON0));
    if ((state & 0xfeu) != 0xfeu ||
        (read32(BIGCORE0_RST_CON0) & 0x330u) ||
        (read32(BIGCORE1_RST_CON0) & 0x330u)) {
        os_log_msg("SMP WFE timeout or reset readback failed; no mailbox release; power cycle\n");
        return;
    }
    write32(ROM_MAILBOX_ENTRY, (uint32_t)entry);
    barrier();
    write32(ROM_MAILBOX_MAGIC, 0xdeadbeafu);
    __asm__ volatile("dsb sy; isb; sev" ::: "memory");
    start = ticks();
    for (unsigned i = 0; i < 4000000u; ++i)
        if (online_mask() == 0xffu || ticks() - start >= 12000000u)
            break;
    smp_status();
    os_log_msg("SMP startup complete; physical reset before update or another start\n");
}

/* Same assembly arithmetic on all CPUs; no cache/MMU changes.
 * Common 24 MHz architectural counter, not CPU clock cycles. */
static void smp_test_mode(unsigned mode)
{
    const uint32_t n = mode >= 7u ? 1u : mode >= 5u ? SMP_ATOMIC_N : mode == 4u ? 1u : mode == 2u ? 256u : 100000u;
    if (!attempted || work_failed || async_active || !app_cpu_ok() || online_mask() != 0xffu ||
        generation == UINT32_MAX) {
        os_log_msg("SMP test refused: requires eight online CPUs and no previous fault\n");
        return;
    }
    barrier();
    for (unsigned i = 1; i < 8; ++i) {
        if (smp_slots[i].el != 3 ||
            (smp_slots[i].mpidr & 0xffffffu) != (i << 8) ||
            (smp_slots[i].sctlr & 5u) ||
            smp_slots[i].result != 524800u + 1024u * i ||
            smp_work_slots[i].done != issued[i] || smp_work_slots[i].request != issued[i] ||
            !stack_guards_ok(i)) {
            work_failed = 1;
            os_log_msg("SMP test refused: invalid worker state; physical reset\n");
            return;
        }
    }
    ++generation;
    for (unsigned i = 1; i < 8; ++i) {
        smp_work_slots[i].iterations = n;
        smp_work_slots[i].mode = mode;
        smp_work_slots[i].outer_sp = 0;
        smp_work_slots[i].local_addr = 0;
        smp_work_slots[i].inner_sp = 0;
    }
    barrier();
    uint64_t start = ticks();
    if (mode >= 5u && mode <= 7u) {
        atomic_start = start + 120000u;
        barrier();
    }
    for (unsigned i = 1; i < 8; ++i) {
        issued[i] = generation;
        smp_work_slots[i].request = generation;
    }
    __asm__ volatile("dsb sy; sev" ::: "memory");
    uint64_t main_start = ticks();
    uint64_t main_sum = mode == 8u ? smp_work_gic(0, n) :
                        mode == 7u ? smp_work_pool(0, n) :
                        mode == 6u ? smp_work_lock(0, n) :
                        mode == 5u ? smp_work_atomic(0, n) :
                        mode == 4u ? smp_work_mmu(0, n) :
                        mode == 2u ? smp_work_c(0, n) :
                        mode == 1u ? smp_work_sum_cached(0, n) : smp_work_sum(0, n);
    uint64_t main_end = ticks();
    unsigned mask = 1;
    for (unsigned poll = 0; poll < 10000000u; ++poll) {
        if ((poll & 63u) == 0)
            shell_capture_rx();
        mask = 1;
        for (unsigned i = 1; i < 8; ++i)
            if (smp_work_slots[i].done == generation)
                mask |= 1u << i;
        if (mask == 0xffu || ticks() - start >= 24000000u)
            break;
    }
    barrier();
    uint64_t elapsed = ticks() - start;
    uint64_t expected = (uint64_t)n * (n + 1u) / 2u;
    unsigned good = main_sum == (mode >= 5u ? n : expected) ? 1u : 0u;
    os_log_dec("SMP work generation ", generation, "");
    os_log_msg(mode == 8u ? "SMP mode: read-only GIC CPU interface\n" :
               mode == 7u ? "SMP mode: WBWA shared task pool\n" :
               mode == 6u ? "SMP mode: WBWA spinlock / ordinary shared updates\n" :
               mode == 5u ? "SMP mode: shared Normal WBWA LDAXR/STLXR\n" :
               mode == 4u ? "SMP mode: scoped EL3 MMU / Normal NC\n" :
               mode == 2u ? "SMP mode: C task / private stacks\n" :
               mode == 1u ? "SMP mode: temporary local ICache\n" : "SMP mode: original SCTLR\n");
    os_log_dec("SMP iterations/core ", n, "");
    os_log_val("SMP work done mask ", mask);
    os_log_dec("CPU0 ticks ", main_end - main_start, "");
    os_log_val("CPU0 sum ", main_sum);
    if (mode == 4u) {
        os_log_val("  PAR DDR ", smp_work_slots[0].outer_sp);
        os_log_val("  SCTLR restored ", smp_work_slots[0].local_addr);
        os_log_val("  ESR ", smp_work_slots[0].inner_sp);
    } else if (mode >= 5u && mode <= 7u) {
        os_log_val("  PAR DDR ", smp_work_slots[0].outer_sp);
        os_log_dec("  exclusive retries ", smp_work_slots[0].local_addr, "");
        os_log_val("  ESR ", smp_work_slots[0].inner_sp);
    }
    for (unsigned i = 1; i < 8; ++i) {
        if (!(mask & (1u << i)))
            continue;
        uint64_t sum = smp_work_slots[i].sum;
        uint64_t dt = smp_work_slots[i].end - smp_work_slots[i].begin;
        os_log_dec("SMP work CPU ", i, "");
        os_log_val("  SUM ", sum);
        os_log_dec("  ticks ", dt, "");
        if (mode == 2u) {
            os_log_val("  outer SP ", smp_work_slots[i].outer_sp);
            os_log_val("  local array ", smp_work_slots[i].local_addr);
            os_log_val("  inner SP ", smp_work_slots[i].inner_sp);
            os_log_msg(stack_result_ok(i) ? "  STACK PASS\n" : "  STACK FAIL\n");
        }
        if (mode == 4u) {
            os_log_val("  PAR DDR ", smp_work_slots[i].outer_sp);
            os_log_val("  SCTLR restored ", smp_work_slots[i].local_addr);
            os_log_val("  ESR ", smp_work_slots[i].inner_sp);
        }
        if (mode >= 5u && mode <= 7u) {
            os_log_val("  PAR DDR ", smp_work_slots[i].outer_sp);
            os_log_dec("  exclusive retries ", smp_work_slots[i].local_addr, "");
            os_log_val("  ESR ", smp_work_slots[i].inner_sp);
        }
        if (sum == (mode >= 5u ? n : mode == 4u ? 1u : expected + (uint64_t)n * i) && stack_guards_ok(i) &&
            (mode != 2u || stack_result_ok(i))) {
            good |= 1u << i;
            os_log_msg("  WORK PASS\n");
        } else {
            os_log_msg("  WORK FAIL\n");
        }
    }
    os_log_val("SMP work pass mask ", good);
    os_log_dec("SMP dispatch ticks ", elapsed, "");
    if (good != 0xffu) {
        work_failed = 1;
        os_log_msg("SMP WORK FAIL; physical reset required\n");
    } else {
        os_log_msg("SMP WORK PASS 8/8; test can repeat\n");
    }
}

void smp_test(void) { smp_test_mode(0); }
void smp_icache_test(void) { smp_test_mode(1); }
void smp_stack_test(void)
{
    smp_test_mode(2);
    if (!work_failed && attempted && online_mask() == 0xffu)
        smp_test_mode(2);
}

/* Selective synchronous task dispatcher, primary CPU only.
 * Worker modes 2/3 are registered C functions. No arbitrary code addresses.
 * A failed/timed-out batch is never reused; physical reset is required. */
struct smp_job {
    uint32_t function;
    uint32_t argument;
};

static uint64_t job_expected(unsigned cpu, const struct smp_job *job)
{
    uint64_t n = job->argument;
    uint64_t sum = n * (n + 1u) / 2u;
    if (job->function == 0u || job->function == 2u)
        return sum + n * cpu;
    return n * (n + 1u) * (2u * n + 1u) / 6u +
           2u * cpu * sum + n * cpu * cpu;
}

static int smp_dispatch_jobs(unsigned target, const struct smp_job jobs[8])
{
    if (!target || (target & ~0xfeu) || !attempted || work_failed || async_active ||
        !app_cpu_ok() || online_mask() != 0xffu || generation == UINT32_MAX) {
        os_log_msg("SMP dispatch refused: invalid target or worker state\n");
        return 0;
    }
    barrier();
    for (unsigned i = 1; i < 8; ++i) {
        if (smp_work_slots[i].request != issued[i] ||
            smp_work_slots[i].done != issued[i] || !stack_guards_ok(i)) {
            work_failed = 1;
            os_log_msg("SMP dispatch refused: mailbox or stack fault\n");
            return 0;
        }
        if ((target & (1u << i)) &&
            ((jobs[i].function != 2u && jobs[i].function != 3u) ||
             !jobs[i].argument || jobs[i].argument > 1024u)) {
            os_log_msg("SMP dispatch refused: invalid function or argument\n");
            return 0;
        }
    }
    ++generation;
    for (unsigned i = 1; i < 8; ++i) {
        if (!(target & (1u << i)))
            continue;
        smp_work_slots[i].mode = jobs[i].function;
        smp_work_slots[i].iterations = jobs[i].argument;
        smp_work_slots[i].outer_sp = 0;
        smp_work_slots[i].inner_sp = 0;
        smp_work_slots[i].local_addr = 0;
    }
    barrier();
    uint64_t start = ticks();
    for (unsigned i = 1; i < 8; ++i) {
        if (!(target & (1u << i)))
            continue;
        issued[i] = generation;
        smp_work_slots[i].request = generation;
    }
    __asm__ volatile("dsb sy; sev" ::: "memory");
    unsigned done = 0;
    for (unsigned poll = 0; poll < 10000000u; ++poll) {
        if ((poll & 63u) == 0)
            shell_capture_rx();
        done = 0;
        for (unsigned i = 1; i < 8; ++i)
            if ((target & (1u << i)) && smp_work_slots[i].done == generation)
                done |= 1u << i;
        if (done == target || ticks() - start >= 24000000u)
            break;
    }
    barrier();
    os_log_dec("SMP job sequence ", generation, "");
    os_log_val("SMP job target mask ", target);
    os_log_val("SMP job done mask ", done);
    unsigned pass = 0, untouched = 0;
    for (unsigned i = 1; i < 8; ++i) {
        unsigned bit = 1u << i;
        if (!(target & bit)) {
            if (smp_work_slots[i].request == issued[i] &&
                smp_work_slots[i].done == issued[i] && stack_guards_ok(i))
                untouched |= bit;
            continue;
        }
        if (!(done & bit))
            continue;
        uint64_t result = smp_work_slots[i].sum;
        os_log_dec("SMP job CPU ", i, "");
        os_log_dec("  function ", jobs[i].function, "");
        os_log_dec("  argument ", jobs[i].argument, "");
        os_log_val("  result ", result);
        if (result == job_expected(i, &jobs[i]) && stack_guards_ok(i) &&
            (jobs[i].function != 2u || stack_result_ok(i)))
            pass |= bit;
    }
    os_log_val("SMP job pass mask ", pass);
    os_log_val("SMP job untouched mask ", untouched);
    if (pass != target || untouched != (0xfeu & ~target)) {
        work_failed = 1;
        os_log_msg("SMP JOB FAIL; physical reset required\n");
        return 0;
    }
    os_log_msg("SMP JOB PASS\n");
    return 1;
}

void smp_jobs_test(void)
{
    struct smp_job jobs[8];
    for (unsigned i = 0; i < 8; ++i) {
        jobs[i].function = i & 1u ? 2u : 3u;
        jobs[i].argument = 32u + i * 17u;
    }
    /* Single core, disjoint groups, mixed all-worker batch. */
    if (!smp_dispatch_jobs(0x02u, jobs) ||
        !smp_dispatch_jobs(0x54u, jobs) ||
        !smp_dispatch_jobs(0xa8u, jobs) ||
        !smp_dispatch_jobs(0xfeu, jobs))
        return;
    /* Existing full-core C task must still work after mixed sequences. */
    smp_stack_test();
    if (!work_failed)
        os_log_msg("SMP SELECTIVE JOBS PASS; full-core regression PASS\n");
}

/* CPU0-owned bounded queues. Workers see only their existing one-slot
 * mailbox, never the queue itself. All queue operations occur in CPU0's
 * cooperative main loop; no IRQ, lock or shared cached data required.
 * One in-flight task per worker, up to four additional queued tasks. */
#define SMP_QUEUE_CAP 4u
#define SMP_ASYNC_TIMEOUT 48000000ULL
struct smp_queue {
    struct smp_job pending[SMP_QUEUE_CAP];
    struct smp_job running;
    unsigned head, count, busy, completed, submitted;
    uint64_t started, last_result;
    struct smp_job last_job;
};
static struct smp_queue queues[8];
static unsigned async_total, async_completed, async_pending_polls;
static uint64_t async_start;
static unsigned async_result; /* 0=not run, 1=passed, 2=failed */
static unsigned async_demo;

static int async_enqueue(unsigned cpu, unsigned function, unsigned argument)
{
    if (!cpu || cpu > 7u ||
        (function != 0u && function != 2u && function != 3u) ||
        !argument || argument > (function == 0u ? 100000u : 1024u))
        return 0;
    struct smp_queue *q = &queues[cpu];
    if (q->count == SMP_QUEUE_CAP)
        return 0;
    unsigned tail = (q->head + q->count) % SMP_QUEUE_CAP;
    q->pending[tail].function = function;
    q->pending[tail].argument = argument;
    ++q->count;
    ++q->submitted;
    ++async_total;
    return 1;
}

static void async_fail(unsigned cpu)
{
    async_active = 0;
    async_result = 2;
    work_failed = 1;
    os_log_dec("SMP ASYNC FAIL CPU ", cpu, "; physical reset required");
}

void smp_async_poll(void)
{
    if (!async_active)
        return;
    unsigned pending = 0, wake = 0;
    for (unsigned i = 1; i < 8; ++i) {
        struct smp_queue *q = &queues[i];
        volatile struct smp_work_slot *slot = &smp_work_slots[i];
        if (q->busy) {
            if (slot->request != issued[i]) {
                async_fail(i);
                return;
            }
            if (slot->done == issued[i]) {
                barrier();
                if (slot->sum != job_expected(i, &q->running) ||
                    !stack_guards_ok(i) ||
                    (q->running.function == 2u && !stack_result_ok(i))) {
                    async_fail(i);
                    return;
                }
                q->last_result = slot->sum;
                q->last_job = q->running;
                q->busy = 0;
                ++q->completed;
                ++async_completed;
                if (!async_demo) {
                    os_log_dec("SMP async done CPU ", i, "");
                    os_log_dec("  function ", q->last_job.function, "");
                    os_log_dec("  argument ", q->last_job.argument, "");
                    os_log_dec("  result ", q->last_result, "");
                }
            } else {
                if (ticks() - q->started >= SMP_ASYNC_TIMEOUT) {
                    async_fail(i);
                    return;
                }
                pending = 1;
                continue;
            }
        }
        if (q->count) {
            if (slot->request != issued[i] || slot->done != issued[i] ||
                !stack_guards_ok(i) || generation == UINT32_MAX) {
                async_fail(i);
                return;
            }
            q->running = q->pending[q->head];
            q->head = (q->head + 1u) % SMP_QUEUE_CAP;
            --q->count;
            slot->mode = q->running.function;
            slot->iterations = q->running.argument;
            slot->outer_sp = 0;
            slot->local_addr = 0;
            slot->inner_sp = 0;
            q->started = ticks();
            q->busy = 1;
            issued[i] = ++generation;
            barrier();
            slot->request = issued[i];
            wake = 1;
            pending = 1;
        }
    }
    if (wake)
        __asm__ volatile("dsb sy; sev" ::: "memory");
    if (pending) {
        if (async_pending_polls != UINT32_MAX)
            ++async_pending_polls;
        return;
    }
    if (async_completed != async_total) {
        async_fail(0);
        return;
    }
    for (unsigned i = 1; i < 8; ++i)
        if (queues[i].completed != queues[i].submitted ||
            (async_demo && queues[i].completed != 3u) || !stack_guards_ok(i)) {
            async_fail(i);
            return;
        }
    async_active = 0;
    async_result = 1;
    os_log_dec("SMP async completed ", async_completed, " jobs");
    os_log_dec("SMP async pending poll passes ", async_pending_polls, "");
    os_log_dec("SMP async elapsed ticks ", ticks() - async_start, "");
    os_log_msg(async_demo ? "SMP ASYNC QUEUE PASS 21/21\n" : "SMP ASYNC JOBS PASS\n");
}

void smp_async_status(void)
{
    os_log_msg(async_active ? "SMP async running\n" :
               async_result == 1u ? "SMP async last PASS\n" :
               async_result == 2u ? "SMP async last FAIL\n" : "SMP async not run\n");
    os_log_dec("SMP async submitted ", async_total, "");
    os_log_dec("SMP async completed ", async_completed, "");
    for (unsigned i = 1; i < 8; ++i) {
        os_log_dec("SMP async CPU ", i, "");
        os_log_dec("  queued ", queues[i].count, "");
        os_log_dec("  busy ", queues[i].busy, "");
        os_log_dec("  completed ", queues[i].completed, "");
        if (queues[i].completed) {
            os_log_dec("  last function ", queues[i].last_job.function, "");
            os_log_dec("  last argument ", queues[i].last_job.argument, "");
            os_log_dec("  last result ", queues[i].last_result, "");
        }
    }
}

static int async_begin(unsigned demo)
{
    if (!attempted || work_failed || async_active || !app_cpu_ok() ||
        online_mask() != 0xffu || generation > UINT32_MAX - 21u) {
        os_log_msg("SMP async refused: invalid worker state or already running\n");
        return 0;
    }
    barrier();
    for (unsigned i = 1; i < 8; ++i)
        if (smp_work_slots[i].request != issued[i] ||
            smp_work_slots[i].done != issued[i] || !stack_guards_ok(i)) {
            work_failed = 1;
            os_log_msg("SMP async refused: mailbox or stack fault\n");
            return 0;
        }
    async_total = async_completed = async_pending_polls = async_result = 0;
    async_demo = demo;
    for (unsigned i = 1; i < 8; ++i) {
        struct smp_queue *q = &queues[i];
        q->head = q->count = q->busy = q->completed = q->submitted = 0;
    }
    async_start = ticks();
    return 1;
}

void smp_async_test(void)
{
    if (!async_begin(1u))
        return;
    for (unsigned i = 1; i < 8; ++i) {
        /* Long assembly task, nested C sum, C square: three FIFO jobs. */
        if (!async_enqueue(i, 0u, 100000u) ||
            !async_enqueue(i, 2u, 32u + i * 17u) ||
            !async_enqueue(i, 3u, 64u + i * 13u)) {
            async_fail(i);
            return;
        }
    }
    async_active = 1;
    os_log_msg("SMP async queued 21 jobs; returning to main loop\n");
    /* Main loop owns dispatch and completion; no waiting in Shell. */
}

/* CPU0-only public submission API. Manual jobs may join a running manual
 * session, but not a self-test. Queue full is a normal refusal, not a fault. */
void smp_async_submit(unsigned cpu, unsigned function, unsigned argument)
{
    if (!cpu || cpu > 7u ||
        (function != 0u && function != 2u && function != 3u) ||
        !argument || argument > (function == 0u ? 100000u : 1024u)) {
        os_log_msg("SMP submit refused: invalid CPU, function or argument\n");
        return;
    }
    if (work_failed || generation > UINT32_MAX - 36u ||
        (async_active && (async_demo || async_total == UINT32_MAX))) {
        os_log_msg("SMP submit refused: fault, sequence limit or self-test active\n");
        return;
    }
    if (!async_active && !async_begin(0u))
        return;
    if (!async_enqueue(cpu, function, argument)) {
        os_log_msg("SMP submit refused: queue full\n");
        return;
    }
    async_active = 1;
    os_log_dec("SMP submit accepted CPU ", cpu, "");
}

/* Raw clock snapshot, no rate changes. TF-A rk3588_clk.c and soc.h.
 * Do not infer PLL output from dividers alone; PVTPLL and bypass matter. */
void smp_clocks(void)
{
    if (!app_cpu_ok()) {
        os_log_msg("SMP clocks refused: requires EL3 M=C=0\n");
        return;
    }
    static const uintptr_t big[2] = {0xfd810000UL, 0xfd812000UL};
    static const uintptr_t grf[2] = {0xfd590000UL, 0xfd592000UL};
    barrier();
    for (unsigned i = 0; i < 2; ++i) {
        uintptr_t b = big[i], p = b + i * 0x20u;
        uint32_t sel0 = read32(b + 0x300);
        uint32_t sel1 = read32(b + 0x304);
        uint32_t sel2 = read32(b + 0x308);
        os_log_dec("SMP BIGCORE ", i, "");
        os_log_val("  MODE_CON0 ", read32(b + 0x280));
        os_log_val("  CLKSEL_CON0 ", sel0);
        os_log_val("  CLKSEL_CON1 ", sel1);
        os_log_val("  CLKSEL_CON2 ", sel2);
        os_log_val("  CLKGATE_CON0 ", read32(b + 0x800));
        os_log_val("  PLL_CON0 ", read32(p));
        os_log_val("  PLL_CON1 ", read32(p + 4));
        os_log_val("  PLL_CON2 ", read32(p + 8));
        os_log_val("  PLL_CON6 ", read32(p + 24));
        os_log_val("  PVTPLL_CON0_L ", read32(grf[i]));
        os_log_val("  PVTPLL_STATUS ", read32(grf[i] + 0x18));
        os_log_dec("  normal parent (0=XIN,1=GPLL,2=BPLL) ", (sel0 >> 6) & 3u, "");
        os_log_dec("  path CPU pair first ", (sel0 >> 13) & 3u, "");
        os_log_dec("  path CPU pair second ", (sel1 >> 5) & 3u, "");
        os_log_dec("  normal divider first ", ((sel0 >> 8) & 31u) + 1u, "");
        os_log_dec("  normal divider second ", (sel1 & 31u) + 1u, "");
    }
    os_log_val("SMP DSU MODE_CON0 ", read32(0xfd818280UL));
    os_log_val("SMP DSU CLKSEL_CON0 ", read32(0xfd818300UL));
    os_log_val("SMP DSU CLKSEL_CON1 ", read32(0xfd818304UL));
    os_log_val("SMP DSU CLKSEL_CON4 ", read32(0xfd818310UL));
    os_log_val("SMP DSU CLKSEL_CON5 ", read32(0xfd818314UL));
    os_log_val("SMP DSU CLKSEL_CON6 ", read32(0xfd818318UL));
    os_log_val("SMP DSU CLKSEL_CON7 ", read32(0xfd81831cUL));
    os_log_val("SMP LPLL_CON0 ", read32(0xfd818040UL));
    os_log_val("SMP LPLL_CON1 ", read32(0xfd818044UL));
    os_log_val("SMP LPLL_CON2 ", read32(0xfd818048UL));
    os_log_val("SMP LPLL_CON6 ", read32(0xfd818058UL));
    os_log_val("SMP LIT PVTPLL_STATUS ", read32(0xfd594060UL));
    os_log_val("SMP DSU PVTPLL_STATUS ", read32(0xfd598080UL));
    os_log_val("SMP GPLL MODE_CON0 ", read32(0xfd7c0280UL));
    os_log_val("SMP GPLL_CON0 ", read32(0xfd7c01c0UL));
    os_log_val("SMP GPLL_CON1 ", read32(0xfd7c01c4UL));
    os_log_val("SMP GPLL_CON2 ", read32(0xfd7c01c8UL));
    os_log_val("SMP GPLL_CON6 ", read32(0xfd7c01d8UL));
    os_log_msg("SMP clocks snapshot complete (read-only)\n");
}

/* Linux clk-rk3588.c and TF-A rk3588_clk.c agree on parent select and
 * core divider offsets. Use only the observed XIN/normal cold path.
 * GPLL itself, other clocks, PMIC and DDR are never written here.
 * Staged trial: first <=200 MHz; on the observed 594 MHz GPLL only,
 * optionally /2 (297 MHz) after the first stage passes. Restore XIN each stage.
 * This is a laboratory test, not a DVFS policy. */
#define BIG_SRC_MASK 0x00c0u
#define BIG_GPLL_DIV_MASK 0x003eu
#define BIG_FIRST_DIV_MASK 0x1f00u
#define BIG_SECOND_DIV_MASK 0x001fu

static int clock_field(uintptr_t addr, uint32_t mask, uint32_t value)
{
    write32(addr, (mask << 16) | (value & mask));
    barrier();
    return (read32(addr) & mask) == (value & mask);
}

static uint64_t gpll_trial_rate(void)
{
    uint32_t mode = read32(0xfd7c0280UL);
    uint32_t con0 = read32(0xfd7c01c0UL);
    uint32_t con1 = read32(0xfd7c01c4UL);
    uint32_t con2 = read32(0xfd7c01c8UL);
    uint32_t con6 = read32(0xfd7c01d8UL);
    unsigned p = con1 & 0x3fu, m = con0 & 0x3ffu, s = (con1 >> 6) & 7u;
    os_log_val("SMP GPLL MODE ", mode);
    os_log_val("SMP GPLL CON0 ", con0);
    os_log_val("SMP GPLL CON1 ", con1);
    os_log_val("SMP GPLL CON2 ", con2);
    os_log_val("SMP GPLL CON6 ", con6);
    /* Integer, powered, locked, normal mode only. */
    if (((mode >> 2) & 3u) != 1u || !p || !m ||
        (con1 & (1u << 13)) || (con2 & 0xffffu) || !(con6 & 0x8000u))
        return 0;
    uint64_t hz = (24000000ULL * m / p) >> s;
    os_log_dec("SMP decoded GPLL Hz ", hz, "");
    return hz >= 400000000ULL && hz <= 1600000000ULL ? hz : 0;
}

static int workers_idle(void)
{
    barrier();
    if (!attempted || work_failed || async_active || !app_cpu_ok() || online_mask() != 0xffu)
        return 0;
    for (unsigned i = 1; i < 8; ++i)
        if (smp_work_slots[i].done != issued[i] ||
            smp_work_slots[i].request != issued[i])
            return 0;
    /* Confirm the hardware reports all secondaries parked. */
    uint64_t t = ticks();
    for (unsigned i = 0; i < 100000u; ++i) {
        if ((read32(SYSGRF_SOC_STATUS3) & 0xfeu) == 0xfeu)
            return 1;
        if (ticks() - t >= 2400000u)
            break;
    }
    return 0;
}

void smp_mmu_test(void)
{
    if (!workers_idle() || generation == UINT32_MAX) {
        os_log_msg("SMP MMU refused: workers not idle or fault\n");
        return;
    }
    struct loader_mmu_tables *t = (struct loader_mmu_tables *)LM_MMU_TABLE_BASE;
    if (!loader_mmu_build(t, LM_MMU_TABLE_BASE)) {
        os_log_msg("SMP MMU refused: page table build failed\n");
        return;
    }
    for (unsigned i = 0; i < 8; ++i) {
        volatile uint64_t *p = (volatile uint64_t *)(LM_MMU_TEST_BASE + i * SMP_MMU_STRIDE);
        *p = SMP_MMU_PATTERN ^ i;
    }
    /* Immutable tables until all cores have returned to M=C=0. */
    barrier();
    smp_work_slots[0].outer_sp = 0;
    smp_work_slots[0].local_addr = 0;
    smp_work_slots[0].inner_sp = 0;
    smp_test_mode(4u);
    if (!workers_idle()) {
        work_failed = 1;
        os_log_msg("SMP MMU FAIL; physical reset required\n");
        return;
    }
    /* Check scratch after completion; only CPU0 owns it again. */
    for (unsigned i = 0; i < 8; ++i) {
        volatile uint64_t *p = (volatile uint64_t *)(LM_MMU_TEST_BASE + i * SMP_MMU_STRIDE);
        if (*p != ~(SMP_MMU_PATTERN ^ i)) {
            work_failed = 1;
            os_log_msg("SMP MMU scratch FAIL; physical reset required\n");
            return;
        }
    }
    for (unsigned i = 0; i < 8; ++i)
        *(volatile uint64_t *)(LM_MMU_TEST_BASE + i * SMP_MMU_STRIDE) = 0;
    barrier();
    os_log_msg("SMP MMU PASS 8/8; Normal NC, M=C=0 restored\n");
}

static void smp_shared_test(unsigned lock)
{
    if (!workers_idle() || generation == UINT32_MAX) {
        os_log_msg("SMP atomic refused: workers not idle or fault\n");
        return;
    }
    struct loader_mmu_tables *t = (struct loader_mmu_tables *)LM_MMU_TABLE_BASE;
    if (!loader_mmu_build_cache(t, LM_MMU_TABLE_BASE)) {
        os_log_msg("SMP atomic refused: table build failed\n");
        return;
    }
    volatile uint64_t *p = (volatile uint64_t *)SMP_ATOMIC_ADDR;
    volatile uint64_t *gate = (volatile uint64_t *)SMP_ATOMIC_GATE;
    /* lock, ordinary counter, owner sentinel, complementary counter. */
    p[0] = 0;
    p[1] = 0;
    p[2] = 0;
    p[3] = UINT64_MAX;
    for (unsigned i = 0; i < 8; ++i)
        gate[i] = 0;
    smp_work_slots[0].outer_sp = 0;
    smp_work_slots[0].local_addr = 0;
    smp_work_slots[0].inner_sp = 0;
    barrier();
    smp_test_mode(lock ? 6u : 5u);
    /* Do not access the counter if a worker may still be running. */
    if (!workers_idle()) {
        work_failed = 1;
        os_log_msg("SMP atomic FAIL; physical reset required\n");
        return;
    }
    uint64_t total = lock ? p[1] : p[0];
    for (unsigned i = 0; i < 8; ++i)
        if (gate[i] != 2u) {
            work_failed = 1;
            os_log_msg("SMP atomic rendezvous FAIL; physical reset required\n");
            return;
        }
    os_log_dec(lock ? "SMP lock counter " : "SMP atomic counter ", total, "");
    os_log_dec("SMP shared expected ", 8u * SMP_ATOMIC_N, "");
    if (lock) {
        os_log_val("SMP lock word ", p[0]);
        os_log_val("SMP owner sentinel ", p[2]);
        os_log_val("SMP complement ", p[3]);
    }
    if (total != 8u * SMP_ATOMIC_N ||
        (lock && (p[0] || p[2] || p[3] != ~total))) {
        work_failed = 1;
        os_log_msg("SMP atomic lost updates; physical reset required\n");
        return;
    }
    for (unsigned i = 0; i < 4; ++i)
        p[i] = 0;
    barrier();
    os_log_msg(lock ? "SMP SPINLOCK PASS 2048/2048; M=C=0 restored\n" :
                      "SMP ATOMIC PASS 2048/2048; M=C=0 restored\n");
}

void smp_atomic_test(void) { smp_shared_test(0); }
void smp_lock_test(void) { smp_shared_test(1); }

void smp_pool_test(void)
{
    if (!workers_idle() || generation == UINT32_MAX) {
        os_log_msg("SMP pool refused: workers not idle or fault\n");
        return;
    }
    struct loader_mmu_tables *t = (struct loader_mmu_tables *)LM_MMU_TABLE_BASE;
    if (!loader_mmu_build_cache(t, LM_MMU_TABLE_BASE)) {
        os_log_msg("SMP pool refused: table build failed\n");
        return;
    }
    volatile uint64_t *gate = (volatile uint64_t *)SMP_ATOMIC_GATE;
    for (unsigned i = 0; i < 8; ++i)
        gate[i] = 0;
    smp_pool_prepare(SMP_ATOMIC_ADDR);
    smp_work_slots[0].outer_sp = 0;
    smp_work_slots[0].local_addr = 0;
    smp_work_slots[0].inner_sp = 0;
    barrier();
    smp_test_mode(7u);
    if (!workers_idle()) {
        work_failed = 1;
        os_log_msg("SMP POOL FAIL; physical reset required\n");
        return;
    }
    for (unsigned i = 0; i < 8; ++i)
        if (gate[i] != 2u) {
            work_failed = 1;
            os_log_msg("SMP POOL rendezvous FAIL; physical reset required\n");
            return;
        }
    if (!smp_pool_verify(SMP_ATOMIC_ADDR)) {
        work_failed = 1;
        os_log_msg("SMP POOL result FAIL; physical reset required\n");
        return;
    }
    os_log_msg("SMP SHARED POOL PASS 64/64; M=C=0 restored\n");
}

/* RK3588 Linux DT: GICD 0xfe600000/64KiB, GICR 0xfe680000/1MiB.
 * Discover frames using GICR_TYPER rather than assuming CPU order.
 * Never access beyond the documented window; no writes to the GIC. */
#define SMP_GICD 0xfe600000UL
#define SMP_GICR 0xfe680000UL
#define SMP_GICR_SIZE 0x100000UL

void smp_gic_info(void)
{
    if (!workers_idle() || generation == UINT32_MAX) {
        os_log_msg("SMP GIC refused: workers not idle or fault\n");
        return;
    }
    uint32_t pidr2 = read32(SMP_GICD + 0xffe8u);
    unsigned version = (pidr2 >> 4) & 15u;
    os_log_val("GICD PIDR2 ", pidr2);
    os_log_dec("GIC architecture revision ", version, "");
    if (version != 3u && version != 4u) {
        os_log_msg("SMP GIC refused: unexpected architecture revision\n");
        return;
    }
    os_log_val("GICD CTLR ", read32(SMP_GICD));
    os_log_val("GICD TYPER ", read32(SMP_GICD + 4u));
    unsigned found = 0, last = 0;
    for (uintptr_t off = 0; off + 0x20000u <= SMP_GICR_SIZE;) {
        uintptr_t b = SMP_GICR + off;
        /* TYPER is read-only/static; split 32-bit reads are sufficient. */
        uint32_t lo = read32(b + 8u), aff = read32(b + 12u);
        unsigned cpu = (aff >> 8) & 0xffu;
        os_log_val("GICR base ", b);
        os_log_val("  TYPER ", ((uint64_t)aff << 32) | lo);
        os_log_val("  WAKER ", read32(b + 0x14u));
        os_log_val("  IGROUPR0 ", read32(b + 0x10080u));
        os_log_val("  IGRPMODR0 ", read32(b + 0x10d00u));
        os_log_val("  ISENABLER0 ", read32(b + 0x10100u));
        os_log_val("  ISPENDR0 ", read32(b + 0x10200u));
        os_log_val("  ISACTIVER0 ", read32(b + 0x10300u));
        if (cpu >= 8u || aff != (cpu << 8) || (found & (1u << cpu))) {
            os_log_msg("SMP GIC unexpected redistributor affinity\n");
            return;
        }
        found |= 1u << cpu;
        if (lo & (1u << 4)) {
            last = 1;
            break;
        }
        off += lo & 2u ? 0x40000u : 0x20000u;
    }
    os_log_val("GICR affinity mask ", found);
    if (found != 0xffu || !last) {
        os_log_msg("SMP GIC redistributor topology incomplete\n");
        return;
    }
    smp_test_mode(8u);
    if (work_failed)
        return;
    for (unsigned i = 0; i < 8; ++i) {
        volatile const struct smp_gic_cpu *p = &gic_cpu[i];
        os_log_dec("GIC CPU ", i, "");
        os_log_val("  MPIDR ", p->mpidr);
        os_log_val("  ID_AA64PFR0 ", p->pfr0);
        os_log_val("  DAIF ", p->daif);
        os_log_val("  SCR_EL3 ", p->scr);
        os_log_val("  VBAR_EL3 ", p->vbar);
        os_log_val("  ICC_SRE_EL3 ", p->sre);
        if (p->sre & 1u) {
            os_log_val("  ICC_CTLR_EL3 ", p->ctlr);
            os_log_val("  ICC_PMR_EL1 ", p->pmr);
            os_log_val("  ICC_IGRPEN0_EL1 ", p->igrpen0);
            os_log_val("  ICC_IGRPEN1_EL3 ", p->igrpen1);
        } else {
            os_log_msg("  SRE disabled; other ICC registers not read\n");
        }
    }
    os_log_msg("SMP GIC SNAPSHOT PASS 8/8; read-only, no IRQ enabled\n");
}

static int smp_speed_stage(uint64_t rate, unsigned div)
{
    static const uintptr_t b[2] = {0xfd810000UL, 0xfd812000UL};
    uint32_t old0[2], old1[2];
    if (!workers_idle()) {
        os_log_val("SMP idle WFE state ", read32(SYSGRF_SOC_STATUS3));
        os_log_msg("SMP speed refused: workers not idle\n");
        return 0;
    }
    if (!div || rate / div > 297000000ULL)
        return 0;
    for (unsigned i = 0; i < 2; ++i) {
        old0[i] = read32(b[i] + 0x300);
        old1[i] = read32(b[i] + 0x304);
        if (old0[i] != 0x0102u || old1[i] != 0x5f81u ||
            (read32(b[i] + 0x280) & 3u) != 0 ||
            (read32(b[i] + 0xa00) & 0x330u)) {
            os_log_msg("SMP speed refused: clock baseline differs from validated XIN state\n");
            return 0;
        }
    }
    os_log_dec("SMP GPLL Hz ", rate, "");
    os_log_dec("SMP trial core divider ", div, "");
    os_log_dec("SMP trial A76 Hz (derived) ", rate / div, "");
    int ok = 1;
    /* Program both core dividers before selecting the faster parent. */
    for (unsigned i = 0; i < 2 && ok; ++i) {
        ok = clock_field(b[i] + 0x304, BIG_SECOND_DIV_MASK, div - 1u) &&
             clock_field(b[i] + 0x300, BIG_FIRST_DIV_MASK | BIG_GPLL_DIV_MASK, (div - 1u) << 8) &&
             clock_field(b[i] + 0x300, BIG_SRC_MASK, 1u << 6);
    }
    for (unsigned i = 0; i < 2; ++i) {
        os_log_val("SMP trial CLKSEL0 ", read32(b[i] + 0x300));
        os_log_val("SMP trial CLKSEL1 ", read32(b[i] + 0x304));
    }
    if (ok) {
        delay(2);
        os_log_msg("SMP trial: original ICache state\n");
        smp_test();
        if (!work_failed) {
            os_log_msg("SMP trial: temporary ICache\n");
            smp_icache_test();
        }
    }
    /* Never deliberately switch clocks on an unresponsive worker. */
    if (!workers_idle()) {
        work_failed = 1;
        os_log_msg("SMP trial idle confirmation failed; physical reset required\n");
        return 0;
    }
    int restored = 1;
    /* Switch back to XIN before reducing the original dividers. Restore
     * only fields touched by this experiment. Try both groups on failure. */
    for (unsigned i = 0; i < 2; ++i) {
        int r = clock_field(b[i] + 0x300, BIG_SRC_MASK, old0[i]);
        if (r) {
            int a = clock_field(b[i] + 0x300, BIG_FIRST_DIV_MASK | BIG_GPLL_DIV_MASK, old0[i]);
            int c = clock_field(b[i] + 0x304, BIG_SECOND_DIV_MASK, old1[i]);
            r = a && c && read32(b[i] + 0x300) == old0[i] &&
                read32(b[i] + 0x304) == old1[i];
        }
        restored &= r;
        os_log_val("SMP restored CLKSEL0 ", read32(b[i] + 0x300));
        os_log_val("SMP restored CLKSEL1 ", read32(b[i] + 0x304));
    }
    if (!ok || !restored) {
        work_failed = 1;
        os_log_msg("SMP clock trial failed; physical reset required\n");
        return 0;
    }
    os_log_msg("SMP clock trial restored; baseline retest\n");
    smp_test();
    if (!work_failed)
        os_log_msg("SMP clock trial PASS (registers restored)\n");
    return !work_failed;
}

void smp_speed_trial(void)
{
    uint64_t rate = gpll_trial_rate();
    if (!rate) {
        os_log_msg("SMP speed refused: GPLL mode, lock or rate invalid\n");
        return;
    }
    unsigned div = rate <= 800000000ULL ? 4u : 8u;
    os_log_msg("SMP speed stage 1: conservative baseline\n");
    if (!smp_speed_stage(rate, div))
        return;
    /* Only advance the exact GPLL configuration observed on this board.
     * No voltage changes or PLL programming. Recheck PLL before stage 2. */
    if (rate != 594000000ULL) {
        os_log_msg("SMP speed stage 2 skipped: requires measured 594 MHz GPLL\n");
        return;
    }
    if (gpll_trial_rate() != rate) {
        os_log_msg("SMP speed stage 2 refused: GPLL changed\n");
        return;
    }
    os_log_msg("SMP speed stage 2: 297 MHz trial\n");
    if (!smp_speed_stage(rate, 2u))
        return;
    os_log_msg("SMP speed sweep PASS: 148.5 / 297 MHz, XIN restored\n");
}

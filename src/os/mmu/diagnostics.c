#include "diagnostics.h"
#include "loader_mmu_layout.h"
#include "loader_memory_map.h"
#include "arch/arm64/cpu.h"
#include "log/log.h"
#include "shell/shell.h"

#define val os_log_val
#define dec os_log_dec
#define raw_text shell_raw_text

/* Read-only diagnostics: do not change system registers or cache state. */
void mmu_cpu_status(void) {
    uint64_t el, midr, mpidr, sctlr, ctr, mmfr, tcr, mair, ttbr;
    __asm__ volatile("mrs %0, CurrentEL; mrs %1, midr_el1; mrs %2, mpidr_el1"
                     : "=r"(el), "=r"(midr), "=r"(mpidr));
    val("CurrentEL ", el >> 2);
    val("MIDR_EL1 ", midr);
    val("MPIDR_EL1 ", mpidr);
    if (el != 12) {
        raw_text("EL3 required for MMU status\r\n");
        return;
    }
    __asm__ volatile("mrs %0, sctlr_el3; mrs %1, ctr_el0; mrs %2, id_aa64mmfr0_el1"
                     : "=r"(sctlr), "=r"(ctr), "=r"(mmfr));
    __asm__ volatile("mrs %0, tcr_el3; mrs %1, mair_el3; mrs %2, ttbr0_el3"
                     : "=r"(tcr), "=r"(mair), "=r"(ttbr));
    val("SCTLR_EL3 ", sctlr);
    raw_text(sctlr & 1u ? "MMU: ON\r\n" : "MMU: OFF\r\n");
    raw_text(sctlr & 4u ? "DCache: ON\r\n" : "DCache: OFF\r\n");
    raw_text(sctlr & (1u << 12) ? "ICache: ON\r\n" : "ICache: OFF\r\n");
    val("CTR_EL0 ", ctr);
    dec("DCache min line: ", 4u << ((ctr >> 16) & 15u), " bytes");
    val("ID_AA64MMFR0_EL1 ", mmfr);
    val("TCR_EL3 ", tcr);
    val("MAIR_EL3 ", mair);
    val("TTBR0_EL3 ", ttbr);
}


extern int loader_mmu_probe(uint64_t tables, uint64_t scratch, uint64_t result[10], uint64_t tcr,
                            uint64_t mair, unsigned mode);

int mmu_test_cpu_ready(uint64_t *saved_sctlr) {
    uint64_t sctlr, daif, mmfr, spsel;
    __asm__ volatile("mrs %0,sctlr_el3; mrs %1,daif; mrs %2,id_aa64mmfr0_el1; mrs %3,spsel"
                     : "=r"(sctlr), "=r"(daif), "=r"(mmfr), "=r"(spsel));
    if ((sctlr & ((1u << 25) | (1u << 19) | (1u << 12) | 5u)) || (daif & 0x3c0u) != 0x3c0u ||
        spsel != 1 || ((mmfr >> 28) & 15u) == 15u) {
        raw_text("MMU test refused: CPU preconditions\r\n");
        return 0;
    }
    *saved_sctlr = sctlr;
    return 1;
}

/* Caller checks service ownership and CPU preconditions before entering. */
void mmu_test_run(unsigned cache, uint64_t sctlr) {
    struct loader_mmu_tables *t = (struct loader_mmu_tables *)LM_MMU_TABLE_BASE;
    volatile uint64_t *scratch = (volatile uint64_t *)LM_MMU_TEST_BASE;
    const uint64_t pattern = 0x524b333538384d4dull;
    uint64_t result[10] = {0};
    if (cache) {
        uint64_t ctr;
        __asm__ volatile("mrs %0,ctr_el0" : "=r"(ctr));
        if (((ctr >> 16) & 15u) != 4u) {
            raw_text("Cache test refused: cache line is not 64 bytes\r\n");
            return;
        }
        scratch = (volatile uint64_t *)LM_CACHE_TEST_BASE;
        uint64_t elapsed[2] = {0};
        raw_text("Cache test: dedicated 4 KiB, 16 read passes\r\n");
        for (unsigned phase = 0; phase < 2; ++phase) {
            if (!(phase ? loader_mmu_build_cache(t, LM_MMU_TABLE_BASE)
                        : loader_mmu_build(t, LM_MMU_TABLE_BASE))) {
                raw_text("Cache table build FAIL\r\n");
                return;
            }
            for (unsigned n = 0; n < LM_CACHE_TEST_BYTES / 8u; ++n)
                scratch[n] = 1;
            for (unsigned n = 0; n < 10; ++n)
                result[n] = 0;
            barrier();
            int ok = loader_mmu_probe(LM_MMU_TABLE_BASE, LM_CACHE_TEST_BASE, result, LM_MMU_TCR,
                                      LM_MMU_MAIR, phase ? 1u : 2u);
            uint64_t after;
            __asm__ volatile("mrs %0,sctlr_el3" : "=r"(after));
            val("Cache block descriptor ", t->low_l2[LM_CACHE_TEST_BASE >> 21]);
            val("Cache PAR before C ", result[0]);
            val(phase ? "Cache WB PAR active " : "Cache NC PAR active ", result[9]);
            val("Cache SCTLR active ", result[8]);
            val("Cache SCTLR restored ", after);
            elapsed[phase] = result[6];
            dec(phase ? "WB ticks: " : "NC ticks: ", elapsed[phase], "");
            dec("Cache sum: ", result[7], "");
            val("Cache first before write ", result[3]);
            val("Cache first after clean ", scratch[0]);
            if (!ok || after != sctlr || (result[0] & 1u) || (result[9] & 1u) ||
                (result[0] & 0x0000fffffffff000ull) != LM_CACHE_TEST_BASE ||
                (result[9] & 0x0000fffffffff000ull) != LM_CACHE_TEST_BASE ||
                (result[8] & 5u) != (phase ? 5u : 1u) ||
                (result[9] >> 56) != (phase ? 0xffu : 0x44u) ||
                (t->low_l2[LM_CACHE_TEST_BASE >> 21] & 0x1cu) != (phase ? 8u : 4u) ||
                !elapsed[phase] || result[7] != 8192u || result[3] != 1u || scratch[0] != ~1ull) {
                val("Cache ESR ", result[4]);
                val("Cache FAR ", result[5]);
                raw_text("Cache scoped test FAIL; reboot before retry\r\n");
                return;
            }
        }
        for (unsigned n = 0; n < LM_CACHE_TEST_BYTES / 8u; ++n)
            scratch[n] = 0;
        barrier();
        dec("NC time: ", elapsed[0] / 24u, " us");
        dec("WB time: ", elapsed[1] / 24u, " us");
        dec("Read speed ratio x100: ", elapsed[0] * 100u / elapsed[1], "");
        raw_text("Cache scoped test PASS; MMU/DCache OFF\r\n");
        return;
    }
    if (!loader_mmu_build(t, LM_MMU_TABLE_BASE)) {
        raw_text("MMU table build FAIL\r\n");
        return;
    }
    *scratch = pattern;
    barrier();
    raw_text("MMU test: scoped EL3 translation, DCache OFF\r\n");
    int ok =
        loader_mmu_probe(LM_MMU_TABLE_BASE, LM_MMU_TEST_BASE, result, LM_MMU_TCR, LM_MMU_MAIR, 0);
    uint64_t after;
    __asm__ volatile("mrs %0,sctlr_el3" : "=r"(after));
    val("MMU PAR DDR ", result[0]);
    val("MMU PAR UART ", result[1]);
    val("MMU PAR unmapped ", result[2]);
    val("MMU SCTLR restored ", after);
    if (!ok) {
        val("MMU ESR ", result[4]);
        val("MMU FAR ", result[5]);
    }
    const uint64_t pa_mask = 0x0000fffffffff000ull;
    if (ok && !(result[0] & 1u) && !(result[1] & 1u) && (result[2] & 1u) &&
        (result[0] & pa_mask) == LM_MMU_TEST_BASE && (result[1] & pa_mask) == 0xfeb50000ull &&
        result[3] == pattern && *scratch == ~pattern && after == sctlr)
        raw_text("MMU scoped test PASS; MMU/DCache OFF\r\n");
    else
        raw_text("MMU scoped test FAIL; use RESET if needed\r\n");
    *scratch = 0;
    barrier();
}

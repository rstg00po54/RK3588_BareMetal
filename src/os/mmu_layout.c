#include "loader_mmu_layout.h"
#include "loader_memory_map.h"

#define AF (1ull << 10)
#define SH (3ull << 8)
#define XN (1ull << 54)
#define NORMAL_NC (1ull << 2)
#define BLOCK 1ull
#define TABLE 3ull
#define PAGE 3ull

/* Prototype maps low DDR only; high address window is device, except
 * system SRAM pages. No aliases. DDR executable for existing app ABI;
 * finer XN/RO policy and DMA cache ownership are future work. */
int loader_mmu_build(struct loader_mmu_tables *t, uint64_t phys) {
    if (!t || (phys & (LM_MMU_PAGE - 1u)) || phys > 0x100000000ull - LM_MMU_TABLES * LM_MMU_PAGE)
        return 0;
    for (unsigned i = 0; i < 512; ++i) {
        t->l1[i] = 0;
        t->low_l2[i] = ((uint64_t)i << 21) | AF | SH | NORMAL_NC | BLOCK;
        t->high_l2[i] = 0;
        t->iram_l3[i] = 0;
    }
    t->l1[0] = (phys + LM_MMU_PAGE) | TABLE;
    t->l1[3] = (phys + 2u * LM_MMU_PAGE) | TABLE;
    /* 0xf0000000..0xffffffff (MMIO), skip the block containing SRAM. */
    for (unsigned i = 384; i < 512; ++i)
        t->high_l2[i] = (0xc0000000ull + ((uint64_t)i << 21)) | AF | XN | BLOCK;
    t->high_l2[504] = (phys + 3u * LM_MMU_PAGE) | TABLE;
    /* 0xff000000..0xff0fffff: SRAM, 0xff100000..0xff1fffff unmapped. */
    for (unsigned i = 0; i < 256; ++i)
        t->iram_l3[i] = (0xff000000ull + ((uint64_t)i << 12)) | AF | SH | NORMAL_NC | PAGE;
    return 1;
}

/* Only the dedicated experiment block is WBWA, never the DMA buffers. */
int loader_mmu_build_cache(struct loader_mmu_tables *t, uint64_t phys) {
    if (!loader_mmu_build(t, phys))
        return 0;
    t->low_l2[LM_CACHE_TEST_BASE >> 21] = LM_CACHE_TEST_BASE | AF | SH | (2ull << 2) | XN | BLOCK;
    return 1;
}

/* Only the two complete 64KiB data buffers become WBWA during CPU ownership.
 * Ring, descriptor, guard pages, code, stack and all other RAM remain NC. */
int loader_mmu_build_verify(struct loader_mmu_verify_tables *t, uint64_t phys) {
    if (!t || phys > 0x100000000ull - sizeof(*t) || !loader_mmu_build(&t->base, phys))
        return 0;
    for (unsigned i = 0; i < 512; ++i) {
        uint64_t pa = 0x02000000ull + ((uint64_t)i << 12);
        unsigned wb = (pa >= LM_EMMC_ADMA_DATA && pa < LM_EMMC_ADMA_DATA + LM_TRANSFER_BYTES) ||
                      (pa >= LM_EMMC_VERIFY_DATA && pa < LM_EMMC_VERIFY_DATA + LM_TRANSFER_BYTES);
        t->data_l3[i] = pa | AF | SH | XN | PAGE | (wb ? (2ull << 2) : NORMAL_NC);
    }
    t->base.low_l2[0x02000000u >> 21] = (phys + 4u * LM_MMU_PAGE) | TABLE;
    return 1;
}

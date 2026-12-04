#ifndef LOADER_MMU_LAYOUT_H
#define LOADER_MMU_LAYOUT_H
#include <stdint.h>

/* EL3 4KiB granule, 39-bit VA, 32-bit PA; offline identity-map prototype.
 * Not activated by the resident loader. Keep all RAM non-cacheable for now.
 * Attr0 Device-nGnRnE (0x00), Attr1 Normal NC (0x44), Attr2 Normal WBWA (0xff).
 * Table physical base supplied by caller, 4KiB aligned, below 4GiB. */
#define LM_MMU_PAGE 4096u
#define LM_MMU_TABLES 4u
#define LM_MMU_MAIR 0xff4400ull
#define LM_MMU_TCR 0x80803019ull
struct loader_mmu_tables {
    uint64_t l1[512];
    uint64_t low_l2[512];
    uint64_t high_l2[512];
    uint64_t iram_l3[512];
};
int loader_mmu_build(struct loader_mmu_tables *tables, uint64_t phys);
int loader_mmu_build_cache(struct loader_mmu_tables *tables, uint64_t phys);
struct loader_mmu_verify_tables {
    struct loader_mmu_tables base;
    uint64_t data_l3[512];
};
int loader_mmu_build_verify(struct loader_mmu_verify_tables *tables, uint64_t phys);
#endif

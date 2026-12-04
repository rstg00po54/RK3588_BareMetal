#include <stdio.h>
#include "loader_mmu_layout.h"
#include "loader_memory_map.h"
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            fprintf(stderr, "MMU check failed at line %d\n", __LINE__);                            \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)
static struct loader_mmu_tables tables;
/* Software walk of the exact proposed EL3 descriptors. */
static uint64_t lookup(uint32_t a) {
    unsigned l1 = a >> 30, l2 = (a >> 21) & 511u;
    if (l1 == 0)
        return tables.low_l2[l2];
    if (l1 == 3 && l2 == 504)
        return tables.iram_l3[(a >> 12) & 511u];
    if (l1 == 3)
        return tables.high_l2[l2];
    return 0;
}
int main(void) {
    CHECK(sizeof(tables) == LM_MMU_TABLES * LM_MMU_PAGE);
    CHECK(!loader_mmu_build(&tables, 0x7000001u));
    CHECK(!loader_mmu_build(&tables, 0xffffd000u));
    CHECK(loader_mmu_build(&tables, 0x07000000u));
    CHECK(tables.l1[0] == 0x07001003u && tables.l1[3] == 0x07002003u);
    CHECK(!tables.l1[1] && !tables.l1[2]);
    CHECK(tables.high_l2[504] == 0x07003003u);
    CHECK((lookup(LM_EMMC_ADMA_DATA) & 0x1c) == 4);
    CHECK((lookup(LM_USB_DDR_BASE) & 0x1c) == 4);
    CHECK((lookup(LM_STAGE_BASE) & 0x1c) == 4);
    CHECK((lookup(0xff0c1000u) & 0xfffff000ull) == 0xff0c1000u);
    CHECK((lookup(0xff0dcfffu) & 0x1c) == 4);
    CHECK((lookup(0xfeb50000u) & 0x1c) == 0);
    CHECK(lookup(0xfeb50000u) & (1ull << 54));
    CHECK(lookup(0xfc000000u) & (1ull << 54));
    CHECK(!lookup(0xff100000u) && !lookup(0x80000000u));
    CHECK((lookup(LM_CACHE_TEST_BASE) & 0x1c) == 4);
    CHECK(loader_mmu_build_cache(&tables, LM_MMU_TABLE_BASE));
    CHECK((lookup(LM_CACHE_TEST_BASE) & 0x1c) == 8);
    CHECK((lookup(LM_CACHE_TEST_BASE + LM_CACHE_TEST_BLOCK - 1) & 0x1c) == 8);
    CHECK(lookup(LM_CACHE_TEST_BASE) & (1ull << 54));
    CHECK((lookup(LM_CACHE_TEST_BASE - LM_CACHE_TEST_BLOCK) & 0x1c) == 4);
    CHECK((lookup(LM_CACHE_TEST_BASE + LM_CACHE_TEST_BLOCK) & 0x1c) == 4);
    CHECK((lookup(LM_EMMC_ADMA_DATA) & 0x1c) == 4);
    CHECK((lookup(LM_EMMC_VERIFY_DATA) & 0x1c) == 4);
    CHECK((lookup(LM_USB_DDR_BASE) & 0x1c) == 4);
    CHECK((lookup(LM_MMU_TABLE_BASE) & 0x1c) == 4);
    CHECK((lookup(0xff0c1000u) & 0x1c) == 4);
    static struct loader_mmu_verify_tables v;
    CHECK(sizeof(v) == 5u * LM_MMU_PAGE);
    CHECK(loader_mmu_build_verify(&v, LM_VERIFY_MMU_BASE));
    CHECK(v.base.low_l2[16] == (LM_VERIFY_MMU_BASE + 4u * LM_MMU_PAGE + 3u));
    unsigned wb_pages = 0;
    for (unsigned i = 0; i < 512; ++i) {
        uint64_t pa = 0x02000000ull + ((uint64_t)i << 12);
        unsigned wb = (pa >= LM_EMMC_ADMA_DATA && pa < LM_EMMC_ADMA_DATA + LM_TRANSFER_BYTES) ||
                      (pa >= LM_EMMC_VERIFY_DATA && pa < LM_EMMC_VERIFY_DATA + LM_TRANSFER_BYTES);
        CHECK((v.data_l3[i] & 0x1c) == (wb ? 8u : 4u));
        CHECK((v.data_l3[i] & 0x0000fffffffff000ull) == pa);
        wb_pages += wb;
    }
    CHECK(wb_pages == 32);
    puts("EL3 MMU/Cache layout model PASS");
    return 0;
}

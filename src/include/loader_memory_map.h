#ifndef LOADER_MEMORY_MAP_H
#define LOADER_MEMORY_MAP_H
/* CODE472 固定物理地址：保留已实测布局，不重新分配内存。
 * CODE471 和链接脚本本轮不变。 */
#define LM_GUARD_BYTES 64u
#define LM_TRANSFER_BYTES 65536u
#define LM_USB_DDR_BASE 0x02002000UL
#define LM_USB_IRAM_BASE 0xff0dd100UL
#define LM_USB_IRAM_LARGE 0xff0de400UL
#define LM_USB_LEGACY_READ 0x02100000u
#define LM_EMMC_ADMA_TABLE 0x02120000u
#define LM_EMMC_ADMA_DATA 0x02130000u
#define LM_EMMC_VERIFY_DATA 0x02150000u
#define LM_STAGE_BASE 0x05000000UL
/* DDR resident: separate image, BSS budget, stack, staging and media slot.
 * The image cap is the smallest usable span, rounded down to a sector.
 * The slot boundary is a laboratory layout ceiling, NOT a claim that
 * sectors beyond the legacy slot are empty on any particular card. */
#define LM_DDR_IMAGE_BASE 0x03001000UL
#define LM_DDR_IMAGE_END 0x03ff0000UL
#define LM_DDR_BSS_END 0x04000000UL
#define LM_DDR_STACK_TOP 0x04010000UL
#define LM_LOADER_SLOT_LBA 2048u
#define LM_LOADER_SLOT_END 65536u
#define LM_LOADER_LEGACY_MAX 65536u
#define LM_BOOT_COOKIE 0x32424c52u
#define LM_IMAGE_SPAN (LM_DDR_IMAGE_END - LM_DDR_IMAGE_BASE)
#define LM_STAGE_SPAN ((LM_APP_BASE - LM_STAGE_BASE - LM_GUARD_BYTES) & ~511UL)
#define LM_MEDIA_SPAN ((LM_LOADER_SLOT_END - LM_LOADER_SLOT_LBA - 1u) * 512UL)
#define LM_MIN2(a, b) ((a) < (b) ? (a) : (b))
#define LM_DDR_IMAGE_MAX LM_MIN2(LM_IMAGE_SPAN, LM_MIN2(LM_STAGE_SPAN, LM_MEDIA_SPAN))
#if LOADER_DDR_RESIDENT
#define LM_LOADER_IMAGE_MAX LM_DDR_IMAGE_MAX
#else
#define LM_LOADER_IMAGE_MAX LM_LOADER_LEGACY_MAX
#endif
#define LM_APP_BASE 0x06000000UL
#define LM_APP_STRIDE 0x00200000UL
#define LM_APP_STACK_LO 0x06600000UL
#define LM_APP_STACK_TOP 0x06604000UL
/* Dedicated lab scratch for EL3 MMU probe, never a DMA buffer. */
#define LM_MMU_TABLE_BASE 0x07000000UL
#define LM_MMU_TEST_BASE 0x07004000UL
/* Dedicated 2 MiB WB experiment block; only first 4 KiB touched. */
#define LM_CACHE_TEST_BASE 0x07200000UL
#define LM_CACHE_TEST_BLOCK 0x00200000UL
#define LM_CACHE_TEST_BYTES 4096u
/* Separate 5-page table and temporary fail-stop vectors for DMA verification. */
#define LM_VERIFY_MMU_BASE 0x07008000UL
#define LM_VERIFY_VECTOR_BASE 0x0700d000UL
#if LM_MMU_TEST_BASE + 4096u > LM_VERIFY_MMU_BASE ||                                               \
    LM_VERIFY_MMU_BASE + 5u * 4096u != LM_VERIFY_VECTOR_BASE ||                                    \
    LM_VERIFY_VECTOR_BASE + 4096u > LM_CACHE_TEST_BASE
#error "verify MMU region overlap"
#endif
#if (LM_CACHE_TEST_BASE & (LM_CACHE_TEST_BLOCK - 1u)) ||                                           \
    LM_MMU_TEST_BASE + 4096u > LM_CACHE_TEST_BASE ||                                               \
    LM_CACHE_TEST_BASE + LM_CACHE_TEST_BLOCK > 0x40000000UL
#error "cache test block layout"
#endif
#if LM_APP_STACK_TOP + LM_GUARD_BYTES > LM_MMU_TABLE_BASE ||                                       \
    LM_MMU_TABLE_BASE + 4u * 4096u != LM_MMU_TEST_BASE ||                                          \
    ((LM_MMU_TABLE_BASE | LM_MMU_TEST_BASE) & 4095u)
#error "MMU test region layout"
#endif

#if LM_EMMC_VERIFY_DATA + LM_TRANSFER_BYTES + LM_GUARD_BYTES > LM_DDR_IMAGE_BASE ||                \
    LM_DDR_IMAGE_BASE >= LM_DDR_IMAGE_END || LM_DDR_IMAGE_END >= LM_DDR_BSS_END ||                 \
    LM_DDR_BSS_END >= LM_DDR_STACK_TOP || LM_DDR_STACK_TOP + LM_GUARD_BYTES > LM_STAGE_BASE ||     \
    LM_STAGE_BASE + LM_DDR_IMAGE_MAX + LM_GUARD_BYTES > LM_APP_BASE || (LM_DDR_IMAGE_MAX & 511u)
#error "DDR resident layout overlap or sector alignment"
#endif
/* 检查固定缓冲及哨兵的范围与对齐。 */
#if LM_USB_DDR_BASE + 0x1100u > LM_USB_LEGACY_READ - LM_GUARD_BYTES ||                             \
    LM_USB_LEGACY_READ + LM_TRANSFER_BYTES + LM_GUARD_BYTES >                                      \
        LM_EMMC_ADMA_TABLE - LM_GUARD_BYTES ||                                                     \
    LM_EMMC_ADMA_TABLE + 16u + LM_GUARD_BYTES > LM_EMMC_ADMA_DATA - LM_GUARD_BYTES ||              \
    LM_EMMC_ADMA_DATA + LM_TRANSFER_BYTES + LM_GUARD_BYTES >                                       \
        LM_EMMC_VERIFY_DATA - LM_GUARD_BYTES ||                                                    \
    LM_EMMC_VERIFY_DATA + LM_TRANSFER_BYTES + LM_GUARD_BYTES > LM_STAGE_BASE - LM_GUARD_BYTES ||   \
    LM_STAGE_BASE + LM_TRANSFER_BYTES + LM_GUARD_BYTES > LM_APP_BASE - LM_GUARD_BYTES
#error "CODE472 DDR buffer overlap"
#endif
#if (LM_USB_DDR_BASE & 255u) || (LM_USB_IRAM_BASE & 255u) || (LM_EMMC_ADMA_TABLE & 4095u) ||       \
    (LM_EMMC_ADMA_DATA & 4095u) || (LM_EMMC_VERIFY_DATA & 4095u)
#error "CODE472 DMA alignment mismatch"
#endif
#if LM_USB_IRAM_BASE - LM_GUARD_BYTES < 0xff0dd000UL ||                                            \
    LM_USB_IRAM_BASE + 0x1100u > LM_USB_IRAM_LARGE - LM_GUARD_BYTES ||                             \
    LM_USB_IRAM_LARGE + LM_TRANSFER_BYTES + LM_GUARD_BYTES > 0xff0f0000UL
#error "CODE472 IRAM USB DMA overlap"
#endif
#endif

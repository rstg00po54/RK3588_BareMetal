#ifndef LOADER_VERIFY_CACHE_H
#define LOADER_VERIFY_CACHE_H
/* 仅 main.c 引用。调用者保证固定缓冲、单核独占、无正在访问两缓冲
 * 的 DMA，且进入/退出间只执行 CPU 内存运算；不调用 UART/MMIO。
 * EL3 单地址空间，39-bit VA、32-bit PA、4KiB granule。
 * 默认禁用；不改变其他 Loader/应用的 MMU 运行约定。 */
#define VC_PAGE 4096u
#define VC_SRC ADMA_DATA
#define VC_DST VERIFY_DATA
#define VC_SIZE ADMA_BYTES
#define VC_AF (1ull << 10)
#define VC_SH (3ull << 8)
#define VC_XN (1ull << 54)
#define VC_NC (VC_AF | VC_SH)
#define VC_WB (VC_NC | (1ull << 2))
#if LOADER_COLD_RW_TEST
#include "loader_mmu_layout.h"
#else
static uint64_t vc_l1[512] __attribute__((aligned(4096)));
static uint64_t vc_l2[512] __attribute__((aligned(4096)));
static uint64_t vc_l3[512] __attribute__((aligned(4096)));
#endif
static unsigned vc_line, vc_initialized;
struct verify_cache_state {
    uint64_t sctlr, tcr, ttbr, mair, vbar;
};
static int verify_cache_init(void) {
    uint64_t el, daif, sctlr, ctr, mmfr;
    __asm__ volatile("mrs %0, CurrentEL; mrs %1, daif; mrs %2, sctlr_el3; mrs %3, ctr_el0; mrs %4, "
                     "id_aa64mmfr0_el1"
                     : "=r"(el), "=r"(daif), "=r"(sctlr), "=r"(ctr), "=r"(mmfr));
    /* WXN=1 与 RW 代码块不兼容；EE=1 也不支持本表格式。 */
    if (el != 12 || (daif & 0x3c0u) != 0x3c0u || (sctlr & (5u | (1u << 19) | (1u << 25))) ||
        ((mmfr >> 28) & 15u) == 15u)
        return -1;
    unsigned log = (unsigned)((ctr >> 16) & 15u);
    if (log < 3 || log > 6)
        return -1;
    vc_line = 4u << log;
#if LOADER_COLD_RW_TEST
    if ((sctlr & (1u << 12)) || vc_line != 64u ||
        !loader_mmu_build_verify((struct loader_mmu_verify_tables *)LM_VERIFY_MMU_BASE,
                                 LM_VERIFY_MMU_BASE))
        return -1;
    /* All vector slots fail-stop rather than returning with dirty cache. */
    volatile uint32_t *vectors = (volatile uint32_t *)LM_VERIFY_VECTOR_BASE;
    for (unsigned i = 0; i < 512; ++i)
        vectors[i] = 0x14000000u; /* b . */
    __asm__ volatile("dsb sy; ic iallu; dsb sy; isb" ::: "memory");
#else
    uintptr_t a = (uintptr_t)vc_l1, b = (uintptr_t)vc_l2, c = (uintptr_t)vc_l3;
    if ((a | b | c) & (VC_PAGE - 1u) || a >= 0x40000000u || b >= 0x40000000u || c >= 0x40000000u)
        return -1;
    for (unsigned n = 0; n < 512; ++n) {
        vc_l1[n] = 0;
        vc_l2[n] = ((uint64_t)n << 21) | VC_NC | 1u;
        uint64_t pa = 0x02000000ull + (uint64_t)n * VC_PAGE;
        unsigned cacheable =
            (pa >= VC_SRC && pa < VC_SRC + VC_SIZE) || (pa >= VC_DST && pa < VC_DST + VC_SIZE);
        vc_l3[n] = pa | (cacheable ? VC_WB : VC_NC) | VC_XN | 3u;
    }
    vc_l1[0] = (uint64_t)b | 3u;
    vc_l2[0x02000000u >> 21] = (uint64_t)c | 3u;
#endif
    __asm__ volatile("dsb sy" ::: "memory");
    vc_initialized = 1;
    return 0;
}
static void vc_tlbi(void) {
    __asm__ volatile("dsb sy; tlbi alle3; dsb sy; isb" ::: "memory");
}
static void vc_maint(unsigned clean) {
    for (unsigned n = 0; n < VC_SIZE; n += vc_line) {
        uintptr_t s = VC_SRC + n, d = VC_DST + n;
        if (clean) {
            __asm__ volatile("dc civac, %0; dc civac, %1" ::"r"(s), "r"(d) : "memory");
        } else {
            __asm__ volatile("dc ivac, %0; dc ivac, %1" ::"r"(s), "r"(d) : "memory");
        }
    }
    __asm__ volatile("dsb sy" ::: "memory");
}
static int verify_cache_enter(struct verify_cache_state *s) {
    uint64_t daif;
    __asm__ volatile(
        "mrs %0, sctlr_el3; mrs %1, tcr_el3; mrs %2, ttbr0_el3; mrs %3, mair_el3; mrs %4, daif"
        : "=r"(s->sctlr), "=r"(s->tcr), "=r"(s->ttbr), "=r"(s->mair), "=r"(daif));
    if (!vc_initialized || (s->sctlr & (5u | (1u << 19) | (1u << 25))) || (daif & 0x3c0u) != 0x3c0u)
        return -1;
        /* Attr0=Normal NC, Attr1=Normal WBWA. Table walks NC, inner-shareable.
     * TCR_EL3 RES1[31,23], SH0=3, TG0=4KiB, PS=32bit, T0SZ=25. */
#if LOADER_COLD_RW_TEST
    uint64_t mair = LM_MMU_MAIR, tcr = LM_MMU_TCR, ttbr = LM_VERIFY_MMU_BASE;
    if (s->sctlr & (1u << 12))
        return -1;
    __asm__ volatile("mrs %0,vbar_el3" : "=r"(s->vbar));
    __asm__ volatile("msr vbar_el3,%0; isb" ::"r"((uint64_t)LM_VERIFY_VECTOR_BASE) : "memory");
#else
    uint64_t mair = 0xff44u, tcr = 0x80803019u, ttbr = (uintptr_t)vc_l1;
#endif
    __asm__ volatile(
        "dsb sy; msr mair_el3, %0; msr tcr_el3, %1; msr ttbr0_el3, %2; isb" ::"r"(mair), "r"(tcr),
        "r"(ttbr)
        : "memory");
    vc_tlbi();
    uint64_t m = s->sctlr | 1u;
    __asm__ volatile("msr sctlr_el3, %0; isb" ::"r"(m) : "memory");
    /* 先开启地址翻译而不打开 DCache；丢弃旧的专用数据缓存行，
     * 禁止把上一阶段的旧行写回覆盖刚由 DMA 更新的 DDR。 */
    vc_maint(0);
    m |= 4u;
    __asm__ volatile("msr sctlr_el3, %0; isb" ::"r"(m) : "memory");
    return 0;
}
static void verify_cache_leave(const struct verify_cache_state *s) {
    /* 保存原系统寄存器到 GPR；清理两个专用区域后不再访问它们。
     * 代码/栈/表均 Normal NC，不产生本阶段的脏 DCache 行。 */
    uint64_t sctlr = s->sctlr, tcr = s->tcr, ttbr = s->ttbr, mair = s->mair;
    vc_maint(1);
    __asm__ volatile("dsb sy; msr sctlr_el3, %0; isb" ::"r"(sctlr) : "memory");
    vc_tlbi();
    __asm__ volatile("msr mair_el3, %0; msr tcr_el3, %1; msr ttbr0_el3, %2; isb" ::"r"(mair),
                     "r"(tcr), "r"(ttbr)
                     : "memory");
#if LOADER_COLD_RW_TEST
    __asm__ volatile("msr vbar_el3,%0; isb" ::"r"(s->vbar) : "memory");
#endif
}
#endif

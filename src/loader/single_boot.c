/* MaskROM-only combined image. Keep eMMC IDB and self-update independent. */
#include <stdint.h>
#include "loader_memory_map.h"
#define UART 0xfeb50000ul
#define LOAD_BASE LM_STAGE_BASE
/* Embedded image has a distinct physical SRAM bound, also checked by linker. */
#define LOAD_MAX (0x80000u - 0x20000u - 512u)
#define MARK 0xa5a5a5a5u
extern const uint8_t __single_payload_start[], __single_payload_end[];
extern int direct_usb_quiesce(void);
static void log(const char *s) {
    while (*s) {
        unsigned i;
        for (i = 0; i < 100000u; ++i)
            if (*(volatile uint32_t *)(UART + 0x14) & 32u)
                break;
        if (i == 100000u)
            return;
        *(volatile uint32_t *)UART = (uint8_t)*s++;
    }
}
static uint32_t le32(const volatile uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint32_t crc32(const volatile uint8_t *p, unsigned n) {
    uint32_t c = ~0u;
    while (n--) {
        c ^= *p++;
        for (unsigned j = 0; j < 8; ++j)
            c = (c >> 1) ^ ((0u - (c & 1u)) & 0xedb88320u);
    }
    return ~c;
}
static uint64_t ticks(void) {
    uint64_t t;
    __asm__ volatile("isb; mrs %0,cntpct_el0" : "=r"(t));
    return t;
}
void single_boot_try(void) {
    const volatile uint8_t *hdr = __single_payload_start;
    uintptr_t total = (uintptr_t)__single_payload_end - (uintptr_t)__single_payload_start;
    log("\r\n[singleboot] embedded RLB1 check\r\n");
    if (total < 1024u || total > LOAD_MAX + 512u || le32(hdr) != 0x31424c52u ||
        le32(hdr + 4) != 1u || le32(hdr + 16) != 0xd5034fdfu || le32(hdr + 20) != crc32(hdr, 20))
        goto fail;
    unsigned size = le32(hdr + 8), expected = le32(hdr + 12);
    const volatile uint8_t *src = hdr + 512;
    if (size < 512u || size > LOAD_MAX || size > LM_LOADER_IMAGE_MAX || size % 512u ||
        total != size + 512u || le32(src) != 0xd5034fdfu || crc32(src, size) != expected)
        goto fail;
    log("[singleboot] SRAM CODE472 CRC32 PASS\r\n");
    if (direct_usb_quiesce())
        goto fail;
    volatile uint32_t *pre = (volatile uint32_t *)(LOAD_BASE - 64);
    volatile uint32_t *post = (volatile uint32_t *)(LOAD_BASE + LOAD_MAX);
    volatile uint8_t *dst = (volatile uint8_t *)LOAD_BASE;
    for (unsigned i = 0; i < 16; ++i)
        pre[i] = post[i] = MARK;
    for (unsigned i = 0; i < size; ++i)
        dst[i] = src[i];
    __asm__ volatile("dsb sy" ::: "memory");
    for (unsigned i = 0; i < 16; ++i)
        if (pre[i] != MARK || post[i] != MARK)
            goto fail;
    if (le32(dst) != 0xd5034fdfu || crc32(dst, size) != expected)
        goto fail;
    log("[singleboot] DDR staging CRC32 PASS; direct jump\r\n");
    /* Give the host a real detach interval before the resident gadget. */
    uint64_t start = ticks();
    for (unsigned i = 0; i < 20000000u; ++i)
        if (ticks() - start >= 7200000u)
            break;
    __asm__ volatile(
        "dsb sy; ic iallu; dsb sy; isb; mov x0,xzr; mov x1,xzr; br %0" ::"r"((uint64_t)LOAD_BASE)
        : "x0", "x1", "memory");
    __builtin_unreachable();
fail:
    log("[singleboot] verify/handoff failed; power cycle for rescue\r\n");
}

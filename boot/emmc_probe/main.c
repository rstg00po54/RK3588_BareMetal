#include <stdint.h>
#include "rk3588_emmc.h"
#include "rk3588_sdhci.h"
#include "rk3588_mmc_card.h"

#define UART 0xfeb50000u
#define HOST RK3588_EMMC_BASE
#define POLLS 1000000u

static uint32_t r32(void *ctx, uint32_t a) {
    (void)ctx;
    return *(volatile uint32_t *)(uintptr_t)a;
}
static void w32(void *ctx, uint32_t a, uint32_t v) {
    (void)ctx;
    *(volatile uint32_t *)(uintptr_t)a = v;
    __asm__ volatile("dsb sy" ::: "memory");
}
static uint8_t hr8(void *ctx, uint32_t o) {
    (void)ctx;
    return *(volatile uint8_t *)(uintptr_t)(HOST + o);
}
static uint16_t hr16(void *ctx, uint32_t o) {
    (void)ctx;
    return *(volatile uint16_t *)(uintptr_t)(HOST + o);
}
static uint32_t hr32(void *ctx, uint32_t o) {
    return r32(ctx, HOST + o);
}
static void hw8(void *ctx, uint32_t o, uint8_t v) {
    (void)ctx;
    *(volatile uint8_t *)(uintptr_t)(HOST + o) = v;
    __asm__ volatile("dsb sy" ::: "memory");
}
static void hw16(void *ctx, uint32_t o, uint16_t v) {
    (void)ctx;
    *(volatile uint16_t *)(uintptr_t)(HOST + o) = v;
    __asm__ volatile("dsb sy" ::: "memory");
}
static void hw32(void *ctx, uint32_t o, uint32_t v) {
    w32(ctx, HOST + o, v);
}
static uint64_t ticks(void) {
    uint64_t n;
    __asm__ volatile("isb; mrs %0, cntpct_el0" : "=r"(n));
    return n;
}
static void delay(void *ctx, uint32_t us) {
    (void)ctx;
    uint64_t f;
    __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(f));
    uint64_t start = ticks();
    uint64_t n = (f * us + 999999u) / 1000000u;
    while (ticks() - start < n)
        __asm__ volatile("yield");
}
static void putc(char c) {
    for (unsigned i = 0; i < 0x8000; ++i) {
        if (r32(0, UART + 0x14) & 0x20) {
            w32(0, UART, (uint8_t)c);
            return;
        }
    }
}
static void puts(const char *s) {
    while (*s)
        putc(*s++);
}
static void hex(const char *s, uint64_t n) {
    static const char digits[] = "0123456789abcdef";
    puts(s);
    for (int i = 60; i >= 0; i -= 4)
        putc(digits[(n >> i) & 15]);
    puts("\r\n");
}
static const struct rk3588_emmc_io soc = {0, r32, w32, delay};
static const struct rk3588_sdhci_io host = {
    0, hr8, hr16, hr32, hw8, hw16, hw32, delay
};
static struct rk3588_mmc_card card;

static void dump_host(void) {
    hex("PRESENT ", hr32(0, 0x24));
    hex("CLOCK ", hr16(0, 0x2c));
    hex("POWER ", hr8(0, 0x29));
    hex("IRQ ", hr32(0, 0x30));
    hex("COMMAND ", hr16(0, 0x0e));
    hex("ARGUMENT ", hr32(0, 0x08));
    hex("RESPONSE ", hr32(0, 0x10));
}
static int host_init(void) {
    puts("IO START\r\n");
    int rc = rk3588_emmc_iomux(&soc);
    if (rc)
        return rc;
    puts("IO PASS\r\n");
    rc = rk3588_emmc_clock_set(&soc, 375000);
    if (rc)
        return rc;
    hex("CRU CLK ", r32(0, 0xfd7c0434u));
    puts("HOST RESET START\r\n");
    rc = rk3588_sdhci_reset(&host, 1, 100000);
    if (rc)
        return rc;
    puts("HOST RESET PASS\r\n");
    struct rk3588_sdhci_caps caps;
    rc = rk3588_sdhci_caps(&host, &caps);
    if (rc)
        return rc;
    hex("HOST VERSION ", caps.version);
    hex("HOST CAPS ", caps.caps);
    hex("HOST CAPS1 ", caps.caps1);
    if (caps.version == 0xffffu || caps.caps == 0xffffffffu || !caps.caps)
        return -10;

    /* 标准 SDHCI 低速初始化；不主动切换板级稳压器。
     * 原厂 f320 写 power control，e7fc/e800 设置中断状态使能。 */
    uint8_t power;
    if (caps.caps & (1u << 24))
        power = 0x0e;
    else if (caps.caps & (1u << 25))
        power = 0x0c;
    else if (caps.caps & (1u << 26))
        power = 0x0a;
    else
        return -11;

    hw16(0, 0x2c, 0);
    hw8(0, 0x29, power);
    hw8(0, 0x29, power | 1u);
    delay(0, 10000);
    hw8(0, 0x28, hr8(0, 0x28) & (uint8_t)~0x26u);
    hw16(0, 0x3e, hr16(0, 0x3e) & (uint16_t)~7u);
    hw32(0, 0x30, 0xffffffffu);
    hw32(0, 0x34, 0x027f003bu);
    hw32(0, 0x38, 0);
    hw8(0, 0x2e, 0x0e);
    hw16(0, 0x2c, 1); /* 375 kHz CRU 输入，SDHCI 不再分频 */
    unsigned i;
    for (i = 0; i < 20000; ++i) {
        if (hr16(0, 0x2c) & 2u)
            break;
        delay(0, 1);
    }
    if (i == 20000)
        return -12;
    rc = rk3588_emmc_phy_set(&soc, 375000, 0, 20000);
    if (rc)
        return rc;
    hw16(0, 0x2c, hr16(0, 0x2c) | 4u);
    delay(0, 1000);
    puts("HOST CLOCK PASS\r\n");
    return 0;
}

void emmc_probe_main(void) {
    puts("\r\nSELF CODE472 EMMC PROBE V1 RAM ONLY\r\n");
    uint64_t f;
    __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(f));
    hex("CNTFRQ ", f);
    if (!f || f > 1000000000u)
        return;
    int rc = host_init();
    if (!rc) {
        puts("CARD IDENTIFY START\r\n");
        rc = rk3588_mmc_identify(&host, &card, POLLS, 10000);
        hex("CARD STAGE ", card.stage);
        hex("OCR ", card.ocr);
        hex("R1 ", card.status);
    }
    if (rc) {
        hex("FAIL RC ", (uint64_t)(int64_t)rc);
        dump_host();
        return;
    }
    for (unsigned i = 0; i < 4; ++i)
        hex("CID ", card.cid[i]);
    for (unsigned i = 0; i < 4; ++i)
        hex("CSD ", card.csd[i]);
    hex("EXT CSD REV ", card.ext_csd_rev);
    hex("CARD TYPE ", card.card_type);
    hex("SECTORS ", card.sectors);
    hex("CAPACITY BYTES ", card.capacity_bytes);
    hex("BOOT PART BYTES ", card.boot_partition_bytes);
    puts("EMMC IDENTIFY PASS\r\n");
    puts("NO STORAGE DATA WRITE; NO USB SERVICE\r\n");
}

#include <stdint.h>
#include "rk3588_emmc.h"
#include "rk3588_sdhci.h"
#include "loader_emmc.h"
#include "loader_read_buffer.h"
#include "emmc_write_window.h"
#include "emmc_erase_window.h"
#include "loader_log.h"
#include "loader_log_stamp.h"
#include "emmc_write_perf.h"
#include "loader_platform.h"
#include "loader_crc32.h"
#if defined(LOADER_FLASH_WRITE) && LOADER_FLASH_WRITE
#include "loader_flash_image.h"
#endif
#define HOST RK3588_EMMC_BASE
#define POLLS 1000000u

static uint32_t r32(void *ctx, uint32_t a) {
    (void)ctx;
    return loader_mmio_read32((uintptr_t)a);
}
static void w32(void *ctx, uint32_t a, uint32_t v) {
    (void)ctx;
    loader_mmio_write32((uintptr_t)a, v);
    loader_dsb();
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
    return loader_counter_ticks();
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
    loader_uart_putc(c, 0x8000u, 1u);
}
unsigned loader_log_verbose = LOADER_VERBOSE_LOG;
static uint32_t log_clock_hz;
static unsigned log_timing, log_tuning_loops;
static unsigned log_line_start = 1;
static void puts(const char *s) {
    while (*s) {
        if (log_line_start && *s != '\r' && *s != '\n') {
            loader_log_stamp(putc, ticks());
            const char *p = "[emmc] ";
            while (*p)
                putc(*p++);
            log_line_start = 0;
        }
        if (*s == '\n')
            log_line_start = 1;
        putc(*s++);
    }
}
static void hex(const char *s, uint64_t n) {
    static const char digits[] = "0123456789abcdef";
    puts(s);
    for (int i = 60; i >= 0; i -= 4)
        putc(digits[(n >> i) & 15]);
    puts("\r\n");
}
/* 十进制状态输出；原始寄存器仍使用 hex。 */
static void number(uint64_t n) {
    char digits[20];
    unsigned i = 0;
    do {
        digits[i++] = '0' + n % 10u;
        n /= 10u;
    } while (n);
    while (i)
        putc(digits[--i]);
}
static void dec(const char *s, uint64_t n, const char *suffix) {
    puts(s);
    number(n);
    puts(suffix);
    puts("\r\n");
}
#define debug_hex(...)                                                                             \
    do {                                                                                           \
        if (loader_log_verbose)                                                                    \
            hex(__VA_ARGS__);                                                                      \
    } while (0)
#define debug_puts(s)                                                                              \
    do {                                                                                           \
        if (loader_log_verbose)                                                                    \
            puts(s);                                                                               \
    } while (0)
static const struct rk3588_emmc_io soc = {0, r32, w32, delay};
static const struct rk3588_sdhci_io host = {0, hr8, hr16, hr32, hw8, hw16, hw32, delay};
static struct rk3588_mmc_card card;

static void dump_host(void) {
    hex("present ", hr32(0, 0x24));
    hex("clock ", hr16(0, 0x2c));
    hex("power ", hr8(0, 0x29));
    hex("irq ", hr32(0, 0x30));
    hex("command ", hr16(0, 0x0e));
    hex("argument ", hr32(0, 0x08));
    hex("response ", hr32(0, 0x10));
}
static int host_init(void) {
    debug_puts("io start\r\n");
    int rc = rk3588_emmc_iomux(&soc);
    if (rc)
        return rc;
    debug_puts("io pass\r\n");
    rc = rk3588_emmc_clock_set(&soc, 375000);
    if (rc)
        return rc;
    debug_hex("cru clk ", r32(0, 0xfd7c0434u));
    debug_puts("host reset start\r\n");
    rc = rk3588_sdhci_reset(&host, 1, 100000);
    if (rc)
        return rc;
    debug_puts("host reset pass\r\n");
    struct rk3588_sdhci_caps caps;
    rc = rk3588_sdhci_caps(&host, &caps);
    if (rc)
        return rc;
    debug_hex("host version ", caps.version);
    debug_hex("host caps ", caps.caps);
    debug_hex("host caps1 ", caps.caps1);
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
    debug_puts("host clock pass\r\n");
    return 0;
}

int emmc_probe_identify(void) {
    puts("Detecting eMMC...\r\n");
    log_clock_hz = 0;
    log_timing = 0;
    log_tuning_loops = 0;
    uint64_t f;
    __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(f));
    debug_hex("cntfrq before ", f);
    /* V5.1/V6 已实测：BootROM 交接时 CNTFRQ 为零，物理计数器仍在运行。
     * 只恢复频率寄存器，不重置计数器或写 CRU。 */
    f = 24000000u;
    __asm__ volatile("msr cntfrq_el0, %0; isb" ::"r"(f) : "memory");
    __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(f));
    debug_hex("cntfrq after ", f);
    if (f != 24000000u) {
        puts("timer frequency fail\r\n");
        return -1;
    }
    uint64_t start = ticks();
    unsigned spin;
    for (spin = 0; spin < 100000u; ++spin) {
        if (ticks() != start)
            break;
    }
    if (spin == 100000u) {
        puts("timer stopped; no emmc access\r\n");
        return -1;
    }
    debug_puts("timer pass\r\n");
    int rc = host_init();
    if (!rc) {
        debug_puts("card identify start\r\n");
        rc = rk3588_mmc_identify(&host, &card, POLLS, 10000);
        if (rc || loader_log_verbose) {
            hex("card stage ", card.stage);
            hex("ocr ", card.ocr);
            hex("r1 ", card.status);
        }
    }
    if (rc) {
        hex("fail rc ", (uint64_t)(int64_t)rc);
        dump_host();
        return rc;
    }
    for (unsigned i = 0; i < 4; ++i)
        debug_hex("cid ", card.cid[i]);
    for (unsigned i = 0; i < 4; ++i)
        debug_hex("csd ", card.csd[i]);
    debug_hex("ext csd rev ", card.ext_csd_rev);
    debug_hex("card type ", card.card_type);
    debug_hex("sectors ", card.sectors);
    debug_hex("capacity bytes ", card.capacity_bytes);
    debug_hex("boot part bytes ", card.boot_partition_bytes);
    dec("Capacity: ", card.capacity_bytes / 1048576u, " MiB");
    log_clock_hz = 375000u;
    return 0;
}

const struct rk3588_mmc_card *emmc_probe_card(void) {
    return card.stage == RK_CARD_COMPLETE ? &card : 0;
}

void emmc_probe_main(void) {
    if (!emmc_probe_identify())
        puts("no storage data write; no usb service\r\n");
}

int emmc_probe_read_lba(uint32_t lba, uint8_t data[512]) {
    if (card.stage != RK_CARD_COMPLETE || !(card.ocr & 0x40000000u) || (card.ext_csd[179] & 7u) ||
        lba >= card.sectors)
        return -1;
    int rc = rk3588_sdhci_read_lba(&host, lba, data, &card.status, POLLS);
    if (rc) {
        hex("read lba fail ", lba);
        hex("fail rc ", (uint64_t)(int64_t)rc);
        dump_host();
    }
    return rc;
}

#if defined(LOADER_FLASH_WRITE) && LOADER_FLASH_WRITE
int emmc_probe_write_boot_sector(uint32_t lba,const uint8_t data[512]) {
    if(!data || card.stage!=RK_CARD_COMPLETE || !(card.ocr&0x40000000u) ||
       (card.ext_csd[179]&7u) || (card.ext_csd[33]&1u) || lba>=card.sectors ||
       !((lba>=LF_IDB_LBA && lba-LF_IDB_LBA<LF_IDB_MAX/512u) ||
         (lba>=LF_OS_LBA && lba-LF_OS_LBA<LF_OS_MAX/512u)))
        return -1;
    int rc=rk3588_sdhci_write_single(&host,lba,data,&card.status,POLLS);
    if(rc)return rc;
    for(unsigned i=0;i<2000u;++i){
        struct rk3588_mmc_cmd cmd={.index=13,.argument=(uint32_t)card.rca<<16,.response_type=RK_MMC_R1};
        rc=rk3588_sdhci_command(&host,&cmd,POLLS);
        if(rc||(cmd.response[0]&0xfdf94080u))return -1;
        if((cmd.response[0]&0x1f00u)==0x900u)return 0;
        delay(0,1000);
    }
    return -2;
}
#endif

#ifndef EMMC_HS200
#define EMMC_HS200 0
#endif
#ifndef EMMC_SPEED_TEST
#define EMMC_SPEED_TEST 0
#endif

#ifndef EMMC_MULTI_READ
#define EMMC_MULTI_READ 0
#endif
#ifndef EMMC_ADMA2
#define EMMC_ADMA2 0
#endif
#if EMMC_MULTI_READ && EMMC_SPEED_TEST
static int multi_selftest(void) {
#if EMMC_ADMA_FAST
    uint8_t *buf = (uint8_t *)(uintptr_t)LOADER_READ_BUF_ADDR;
    volatile uint32_t *pre = (volatile uint32_t *)(uintptr_t)(LOADER_READ_BUF_ADDR - 64u);
    volatile uint32_t *post =
        (volatile uint32_t *)(uintptr_t)(LOADER_READ_BUF_ADDR + LOADER_READ_BYTES);
    for (unsigned i = 0; i < 16; ++i)
        pre[i] = post[i] = LOADER_READ_MARK;
    __asm__ volatile("dsb sy" ::: "memory");
#else
    static uint8_t buf[128u * 512u];
#endif
    uint8_t single[512];
    static const unsigned sizes[] = {2, 4, 5, 8, 128};
    if (card.sectors < 128)
        return -1;
    for (unsigned k = 0; k < sizeof sizes / sizeof sizes[0]; ++k) {
        unsigned count = sizes[k];
        debug_hex("cmd18 segmented selftest blocks ", count);
        int rc = emmc_probe_read_blocks(0, count, buf);
        if (rc)
            return rc;
        for (unsigned n = 0; n < count; ++n) {
            rc = rk3588_sdhci_read_lba(&host, n, single, &card.status, POLLS);
            if (rc)
                return rc;
            for (unsigned j = 0; j < 512; ++j)
                if (single[j] != buf[n * 512u + j]) {
                    hex("cmd18 mismatch lba ", n);
                    hex("cmd18 mismatch byte ", j);
                    return -4;
                }
        }
#if EMMC_ADMA_FAST
        debug_hex("adma selftest dma ticks ", emmc_probe_dma_ticks());
#endif
        debug_puts("cmd18 selftest compare pass\r\n");
    }
    return 0;
}
#endif

#if EMMC_SPEED_TEST
/* 只读试验：不改变电压、分区、写保护或存储内容。失败时禁用数据访问。 */
static int speed_clock(uint32_t hz, unsigned timing) {
    struct rk3588_emmc_clock plan;
    if (rk3588_emmc_clock_plan(hz, &plan) || (hr32(0, 0x24) & 3u))
        return -1;
    hw16(0, 0x2c, 0);
    if (rk3588_emmc_clock_set(&soc, hz))
        return -2;
    uint32_t cru = r32(0, 0xfd7c0434u);
    debug_hex("speed cru ", cru);
    if ((cru & 0xff00u) != (plan.cru_value & 0xff00u))
        return -3;
    hw16(0, 0x2c, 1);
    unsigned i;
    for (i = 0; i < 20000; ++i) {
        if (hr16(0, 0x2c) & 2u)
            break;
        delay(0, 1);
    }
    if (i == 20000 || rk3588_emmc_phy_set(&soc, hz, timing, 20000))
        return -4;
    hw16(0, 0x2c, hr16(0, 0x2c) | 4u);
    delay(0, 1000);
    debug_hex("speed host clock ", hr16(0, 0x2c));
    return (hr16(0, 0x2c) & 7u) == 7u ? 0 : -5;
}

static int speed_status(void) {
    struct rk3588_mmc_cmd cmd = {
        .index = 13, .argument = (uint32_t)card.rca << 16, .response_type = RK_MMC_R1};
    int rc = rk3588_sdhci_command(&host, &cmd, POLLS);
    if (loader_log_verbose || rc || (cmd.response[0] & 0xfdf94080u) ||
        (cmd.response[0] & 0x1f00u) != 0x900u)
        hex("speed cmd13 r1 ", cmd.response[0]);
    return rc || (cmd.response[0] & 0xfdf94080u) || (cmd.response[0] & 0x1f00u) != 0x900u ? -1 : 0;
}

static int speed_verify(const uint8_t *reference, unsigned hs) {
    uint8_t buf[512];
    if (speed_status() || rk3588_sdhci_ext_csd(&host, buf, &card.status, POLLS))
        return -1;
    if (loader_log_verbose || (buf[185] & 15u) != hs)
        hex("hs_timing ", buf[185]);
    if ((buf[185] & 15u) != hs || (buf[179] & 7u) || buf[192] != card.ext_csd[192] ||
        buf[196] != card.ext_csd[196] || buf[226] != card.ext_csd[226])
        return -2;
    for (unsigned i = 212; i < 216; ++i)
        if (buf[i] != card.ext_csd[i])
            return -2;
    for (unsigned n = 0; n < 8; ++n) {
        if (rk3588_sdhci_read_lba(&host, n, buf, &card.status, POLLS))
            return -3;
        for (unsigned i = 0; i < 512; ++i)
            if (buf[i] != reference[n * 512u + i]) {
                hex("speed mismatch lba ", n);
                hex("speed mismatch byte ", i);
                return -4;
            }
    }
    return 0;
}

#if EMMC_HS200
/* 固定 1.8V eMMC IO 的 LubanCat4 类板卡实验；不控制 PMIC。
 * 当前 GPLL 已通过 HS SDR 检查，使用 /3 得 198/200MHz。 */
static int hs200_test(const uint8_t *reference, uint32_t m) {
    if (!(card.card_type & 0x10u) || !(hr32(0, 0x44) & 2u) || !(hr8(0, 0x28) & 0x20u) ||
        (hr32(0, 0x24) & 7u))
        return -1;
    debug_puts("hs200: fixed 1.8v io; no regulator changes\r\n");
    uint16_t ctrl = hr16(0, 0x3e);
    if (ctrl & 0x3c00u)
        return -1;
    /* 信号电压选择位，仅控制器内部；板端固定 1.8V。
     * 保持原有 HS SDR 时钟发送 CMD6，随后才进入 SDR104 host 模式。 */
    hw16(0, 0x3e, (ctrl & (uint16_t)~0xc0u) | 8u);
    if (!(hr16(0, 0x3e) & 8u))
        return -2;
    struct rk3588_mmc_cmd cmd = {.index = 6, .argument = 0x03b90200u, .response_type = RK_MMC_R1B};
    int rc = rk3588_sdhci_command(&host, &cmd, POLLS);
    if (loader_log_verbose || rc || (cmd.response[0] & 0xfdf94080u))
        hex("hs200 cmd6 r1 ", cmd.response[0]);
    if (rc || (cmd.response[0] & 0xfdf94080u))
        return -3;
    hw16(0, 0x2c, 0);
    hw16(0, 0x3e, (hr16(0, 0x3e) & (uint16_t)~0xc7u) | 0x0bu);
    if ((hr16(0, 0x3e) & 0x0fu) != 0x0bu || rk3588_emmc_clock_set(&soc, 200000000u) ||
        (r32(0, 0xfd7c0434u) & 0xff00u) != 0x0200u)
        return -4;
    /* 禁用卡时钟期间设置 PHY/DLL；不改变 PLL 本身。 */
    hw16(0, 0x2c, 1);
    unsigned i;
    for (i = 0; i < 20000; ++i) {
        if (hr16(0, 0x2c) & 2u)
            break;
        delay(0, 1);
    }
    if (i == 20000)
        return -5;
    hw16(0, 0x2c, 0);
    rc = rk3588_emmc_hs200_phy(&soc, 20000);
    if (rc || loader_log_verbose)
        hex("hs200 dll status ", hr32(0, 0x840));
    if (rc)
        return -6;
    hw16(0, 0x2c, 1);
    for (i = 0; i < 20000; ++i) {
        if (hr16(0, 0x2c) & 2u)
            break;
        delay(0, 1);
    }
    if (i == 20000)
        return -5;
    hw16(0, 0x2c, 7);
    delay(0, 1000);
    debug_hex("hs200 estimated clock hz ", m * 1000000u);
    debug_hex("hs200 host control2 ", hr16(0, 0x3e));
    unsigned loops = 0;
    debug_puts("hs200 cmd21 tuning start\r\n");
    rc = rk3588_sdhci_tune_hs200(&host, 50000, &loops);
    if (rc || loader_log_verbose) {
        hex("hs200 tuning loops ", loops);
        hex("hs200 tuning control2 ", hr16(0, 0x3e));
    }
    if (rc) {
        hex("hs200 tuning rc ", (uint64_t)(int64_t)rc);
        return -7;
    }
    debug_puts("hs200 cmd21 tuning pass\r\n");
    if (speed_verify(reference, 2))
        return -8;
    debug_puts("hs200 reference compare pass\r\n");
    log_clock_hz = m * 1000000u;
    log_timing = 2;
    log_tuning_loops = loops;
    return 0;
}
#endif

static int speed_test(void) {
    static uint8_t reference[4096];
    if (card.sectors < 8 || (card.ext_csd[185] & 15u))
        return -1;
    for (unsigned n = 0; n < 8; ++n)
        if (rk3588_sdhci_read_lba(&host, n, reference + n * 512u, &card.status, POLLS))
            return -2;
    debug_puts("speed_test(): 375 khz reference pass\r\n");
    if (speed_clock(24000000u, 0) || speed_verify(reference, 0))
        return -3;
    debug_puts("speed_test(): 24 mhz legacy sdr readback pass\r\n");
    log_clock_hz = 24000000u;
#if EMMC_MULTI_READ && !EMMC_ADMA2
    debug_puts("cmd18 selftest: 24 mhz\r\n");
    if (multi_selftest())
        return -7;
#endif
#if EMMC_SPEED_TEST == 2
    /* source 0 对应已知 GPLL；只接受 594/600MHz 整数 PLL 配置。
     * 除 12 后约 49.5/50MHz，低于卡的 52MHz HS 上限。 */
    uint32_t m = r32(0, 0xfd7c01c0u) & 0x3ffu;
    uint32_t ps = r32(0, 0xfd7c01c4u);
    if (!(card.card_type & 2u) || !(hr32(0, 0x40) & (1u << 21)) ||
        (r32(0, 0xfd7c0280u) & 0xcu) != 4u || (ps & 0x21ffu) != 0x82u || (m != 198u && m != 200u) ||
        (r32(0, 0xfd7c01c8u) & 0xffffu) || !(r32(0, 0xfd7c01d8u) & 0x8000u))
        return -4;
    struct rk3588_mmc_cmd cmd = {.index = 6, .argument = 0x03b90100u, .response_type = RK_MMC_R1B};
    debug_puts("speed_test(): cmd6 hs_timing 1\r\n");
    int rc = rk3588_sdhci_command(&host, &cmd, POLLS);
    if (loader_log_verbose || rc || (cmd.response[0] & 0xfdf94080u))
        hex("hs cmd6 r1 ", cmd.response[0]);
    if (rc || (cmd.response[0] & 0xfdf94080u))
        return -5;
    /* 只设置高速 SDR 位，不进入 HS200/DDR52，不修改信号电压。 */
    hw8(0, 0x28, hr8(0, 0x28) | 4u);
    if ((hr8(0, 0x28) & 0x26u) != 0x24u || speed_status() || speed_clock(50000000u, 1) ||
        speed_verify(reference, 1))
        return -6;
    debug_hex("hs estimated clock hz ", m * 250000u);
    debug_puts("speed_test(): hs sdr readback pass\r\n");
    log_clock_hz = m * 250000u;
    log_timing = 1;
#if EMMC_HS200
    rc = hs200_test(reference, m);
    if (rc) {
        hex("hs200 failed stage ", (uint64_t)(int64_t)rc);
        hex("hs200 dll status ", hr32(0, 0x840));
        hex("hs200 control2 ", hr16(0, 0x3e));
        dump_host();
        /* 没有正在运行的 DMA；停止命令/数据线及卡时钟，不在不明卡状态重试。 */
        if (rk3588_sdhci_reset(&host, 6, 100000))
            puts("hs200 line reset failed; cold restart required\r\n");
        hw16(0, 0x2c, 0);
        return -9;
    }
    debug_puts("multiblock selftest: hs200\r\n");
#else
    debug_puts("multiblock selftest: hs sdr\r\n");
#endif
#if EMMC_MULTI_READ
    if (multi_selftest())
        return -8;
#endif
#endif
    return 0;
}
#endif

/* V10：只切换易失 BUS_WIDTH[183]，保留 375 kHz SDR/PIO。
 * 此函数只在完整识别后调用；失败不继续数据访问。 */
#if EMMC_WL_FAST_VERIFY
static int write_verify_selftest(void);
#endif
#if EMMC_ERASE_TEST
/* Linux mmc.c 同样在初始化时设置易失 ERASE_GROUP_DEF。
 * 只设置 byte175=1，不改变分区、写保护或用户数据。 */
static int emmc_enable_erase_group(void) {
    uint8_t ext[512];
    int rc = rk3588_sdhci_ext_csd(&host, ext, &card.status, POLLS);
    if (rc)
        return rc;
    if (loader_log_verbose) {
        dec("ERASE_GROUP_DEF: ", ext[175], "");
        dec("HC_ERASE_GRP_SIZE: ", ext[224], " x 512 KiB");
        dec("ERASE_TIMEOUT_MULT: ", ext[223], "");
    }
    if ((ext[179] & 7u) || ext[192] < 3u || !ext[224] || !ext[223]) {
        puts("Erase unavailable: unsupported geometry\r\n");
        return 0;
    }
    if (!(ext[175] & 1u)) {
        struct rk3588_mmc_cmd cmd = {
            .index = 6, .argument = 0x03af0100u, .response_type = RK_MMC_R1B};
        rc = rk3588_sdhci_command(&host, &cmd, POLLS);
        if (rc || (cmd.response[0] & 0xffffa080u)) {
            hex("ERASE_GROUP_DEF switch failed R1 ", cmd.response[0]);
            return rc ? rc : -4;
        }
        if (speed_status())
            return -4;
        rc = rk3588_sdhci_ext_csd(&host, ext, &card.status, POLLS);
        if (rc)
            return rc;
    }
    if ((ext[179] & 7u) || !(ext[175] & 1u) || !ext[224] || !ext[223] ||
        ext[192] != card.ext_csd[192] || ext[196] != card.ext_csd[196])
        return -4;
    for (unsigned n = 212; n < 216; ++n)
        if (ext[n] != card.ext_csd[n])
            return -4;
    card.ext_csd[175] = ext[175];
    card.ext_csd[224] = ext[224];
    card.ext_csd[223] = ext[223];
    debug_puts("ERASE_GROUP_DEF: enabled and verified\r\n");
    return 0;
}
#endif
unsigned emmc_probe_erase_group(void) {
    return card.stage == RK_CARD_COMPLETE ? emmc_erase_group(card.ext_csd[175], card.ext_csd[224])
                                          : 0;
}
void emmc_log_summary(void) {
    if (card.stage != RK_CARD_COMPLETE) {
        puts("Storage: unavailable\r\n");
        return;
    }
    puts("Mode: ");
    puts(log_timing == 2 ? "HS200" : log_timing == 1 ? "HS SDR" : "Legacy SDR");
    puts(", 8-bit, ");
    number(log_clock_hz / 1000000u);
    if (log_clock_hz % 1000000u) {
        puts(".");
        number((log_clock_hz % 1000000u) / 1000u / 100u);
        if (log_clock_hz < 1000000u) {
            number((log_clock_hz % 100000u) / 10000u);
            number((log_clock_hz % 10000u) / 1000u);
        }
    }
    puts(" MHz (estimated)\r\n");
    if (log_timing == 2)
        dec("CMD21 tuning: PASS, ", log_tuning_loops, " rounds");
    dec("Erase group: ", emmc_probe_erase_group(), " sectors (0 = unknown)");
#if EMMC_ADMA2
    puts("Transfer: ADMA2 (64 KiB max/request)\r\n");
#else
    puts("Transfer: PIO\r\n");
#endif
}
int emmc_probe_bus8(void) {
    if (card.stage != RK_CARD_COMPLETE || !(hr32(0, 0x40) & (1u << 18)) || (card.ext_csd[179] & 7u))
        return -1;
    debug_puts("emmc cmd6: bus_width 8 bit sdr\r\n");
    struct rk3588_mmc_cmd cmd = {.index = 6, .argument = 0x03b70200u, .response_type = RK_MMC_R1B};
    int rc = rk3588_sdhci_command(&host, &cmd, POLLS);
    if (loader_log_verbose || rc || (cmd.response[0] & 0xfdf94080u))
        hex("cmd6 r1 ", cmd.response[0]);
    if (rc || (cmd.response[0] & 0xfdf94080u))
        goto failed;
    /* 卡完成切换后才修改 host 的 8-bit 位；清除 4-bit 位。 */
    hw8(0, 0x28, (hr8(0, 0x28) & (uint8_t)~2u) | 0x20u);
    if ((hr8(0, 0x28) & 0x22u) != 0x20u)
        goto failed;
    cmd = (struct rk3588_mmc_cmd){
        .index = 13, .argument = (uint32_t)card.rca << 16, .response_type = RK_MMC_R1};
    rc = rk3588_sdhci_command(&host, &cmd, POLLS);
    if (loader_log_verbose || rc || (cmd.response[0] & 0xfdf94080u))
        hex("cmd13 r1 ", cmd.response[0]);
    if (rc || (cmd.response[0] & 0xfdf94080u) || (cmd.response[0] & 0x1f00u) != 0x900u)
        goto failed;
    uint8_t check[512];
    rc = rk3588_sdhci_ext_csd(&host, check, &card.status, POLLS);
    if (rc)
        goto failed;
    /* BUS_WIDTH 是 write-only，不把它的读回值当作证明；
     * 验证 8-bit 数据路径读回的稳定字段与原 1-bit 一致。 */
    if (check[192] != card.ext_csd[192] || check[196] != card.ext_csd[196] ||
        check[226] != card.ext_csd[226])
        goto failed;
    for (unsigned i = 212; i < 216; ++i)
        if (check[i] != card.ext_csd[i])
            goto failed;
    debug_puts("emmc bus 8 bit sdr pass\r\n");
#if EMMC_SPEED_TEST
    rc = speed_test();
    if (rc) {
        puts("speed_test(): failed; storage disabled until cold restart\r\n");
        goto failed;
    }
#endif
#if EMMC_WL_FAST_VERIFY
    rc = write_verify_selftest();
    if (rc)
        goto failed;
#endif
#if EMMC_ERASE_TEST
    rc = emmc_enable_erase_group();
    if (rc)
        goto failed;
#endif
    emmc_log_summary();
    puts("Data self-test: PASS\r\n");
    return 0;
failed:
    puts("ERROR: eMMC initialization or data self-test failed\r\n");
    hex("fail rc ", (uint64_t)(int64_t)(rc ? rc : -4));
    dump_host();
    card.stage = RK_CARD_RESET;
    return rc ? rc : -4;
}

#ifndef EMMC_MULTI_READ
#define EMMC_MULTI_READ 0
#endif
#if EMMC_ADMA2
/* 独立于 USB 0x02100000、Loader、热载及应用槽。
 * 仅此固定区域可以作为 eMMC DMA 目的地，CPU 完成后再复制给 USB。 */
#define ADMA_TABLE LM_EMMC_ADMA_TABLE
#define ADMA_DATA LM_EMMC_ADMA_DATA
#define ADMA_BYTES LM_TRANSFER_BYTES
#if EMMC_ADMA_FAST
#define ADMA_MARK LOADER_READ_MARK
static uint64_t adma_last_ticks;
uint64_t emmc_probe_dma_ticks(void) {
    return adma_last_ticks;
}
#else
#define ADMA_MARK 0x5aa53cc3u
#endif
static int adma_guard(uint32_t addr, unsigned bytes, int init) {
    volatile uint32_t *pre = (volatile uint32_t *)(uintptr_t)(addr - 64u);
    volatile uint32_t *post = (volatile uint32_t *)(uintptr_t)(addr + bytes);
    for (unsigned i = 0; i < 16; ++i) {
        if (init)
            pre[i] = post[i] = ADMA_MARK;
        else if (pre[i] != ADMA_MARK || post[i] != ADMA_MARK)
            return -1;
    }
    return 0;
}

static int adma_read(uint32_t lba, unsigned count, uint8_t *data) {
    uint64_t el, sctlr;
    __asm__ volatile("mrs %0, CurrentEL; mrs %1, sctlr_el3" : "=r"(el), "=r"(sctlr));
    if (el != 12 || (sctlr & 5u) || count < 2 || count > 128)
        return -1;
    volatile uint32_t *desc = (volatile uint32_t *)(uintptr_t)ADMA_TABLE;
    volatile uint8_t *buf = (volatile uint8_t *)(uintptr_t)ADMA_DATA;
#if EMMC_ADMA_FAST
    /* USB 已完成上一笔 IN/CSW 才会接收下一个 CBW。
     * 启动自检时 USB 尚未运行。共享缓冲只接受固定地址。 */
    if ((uintptr_t)data != LOADER_READ_BUF_ADDR || adma_guard(ADMA_DATA, ADMA_BYTES, 0))
        return -6;
    adma_last_ticks = 0;
    adma_guard(ADMA_TABLE, 16, 1);
    /* 只初始化未请求尾部；完整 64KiB 请求无 CPU 填充或复制。 */
    volatile uint32_t *tail = (volatile uint32_t *)(uintptr_t)ADMA_DATA;
    for (unsigned n = count * 128u; n < ADMA_BYTES / 4u; ++n)
        tail[n] = 0xa5a5a5a5u;
#else
    adma_guard(ADMA_TABLE, 16, 1);
    adma_guard(ADMA_DATA, ADMA_BYTES, 1);
    /* 每次初始化整个缓冲，校验未请求部分不被 DMA 改写。 */
    for (unsigned n = 0; n < ADMA_BYTES; ++n)
        buf[n] = 0xa5;
#endif
    if (rk3588_sdhci_adma_plan(desc, ADMA_DATA, count))
        return -1;
    __asm__ volatile("dsb sy" ::: "memory");
    uint64_t start = ticks();
    int rc = rk3588_sdhci_adma_read(&host, lba, count, ADMA_TABLE, &card.status, POLLS);
    uint64_t elapsed = ticks() - start;
    __asm__ volatile("dsb sy" ::: "memory");
    if (!rc) {
        if (adma_guard(ADMA_TABLE, 16, 0) || adma_guard(ADMA_DATA, ADMA_BYTES, 0))
            rc = -6;
        for (unsigned n = count * 512u; !rc && n < ADMA_BYTES; ++n)
            if (buf[n] != 0xa5)
                rc = -6;
    }
    if (!rc) {
        struct rk3588_mmc_cmd cmd = {
            .index = 13, .argument = (uint32_t)card.rca << 16, .response_type = RK_MMC_R1};
        rc = rk3588_sdhci_command(&host, &cmd, POLLS);
        if (!rc && ((cmd.response[0] & 0xfdf94080u) || (cmd.response[0] & 0x1f00u) != 0x900u))
            rc = -4;
    }
    if (rc) {
        hex("adma failed rc ", (uint64_t)(int64_t)rc);
        hex("adma error ", hr8(0, 0x54));
        hex("adma address ", hr32(0, 0x58));
        hex("adma remaining blocks ", hr16(0, 6));
        dump_host();
        card.stage = RK_CARD_RESET;
        /* 禁用存储前先停止 DMA；不能证明停止时禁止热载。 */
        if (rk3588_sdhci_reset(&host, 6, 100000) || (hr32(0, 0x24) & 7u)) {
            puts("adma reset failed; cold restart required\r\n");
            for (;;)
                __asm__ volatile("wfe");
        }
        hw16(0, 0x0c, 0);
        hw8(0, 0x28, hr8(0, 0x28) & (uint8_t)~0x18u);
        puts("adma stopped; storage disabled\r\n");
        return rc;
    }
#if EMMC_ADMA_FAST
    adma_last_ticks = elapsed;
    __asm__ volatile("dsb sy" ::: "memory");
#else
    for (unsigned n = 0; n < count * 512u; ++n)
        data[n] = buf[n];
    debug_hex("adma read ticks ", elapsed);
#endif
    return 0;
}
#endif

#if EMMC_MULTI_READ
int emmc_probe_read_blocks(uint32_t lba, unsigned count, uint8_t *data) {
    if (card.stage != RK_CARD_COMPLETE || !(card.ocr & 0x40000000u) || (card.ext_csd[179] & 7u) ||
        !data || count < 2 || count > 128 || lba >= card.sectors || count > card.sectors - lba)
        return -1;
#if EMMC_ADMA2
    return adma_read(lba, count, data);
#else
    /* RK35xx PIO 在低于 HS200 的模式下每条 CMD18 不超过 4 块。
     * 上层仍可请求 128 块；单块尾部使用 CMD17。 */
    uint64_t start = ticks();
    unsigned offset = 0, done = 0, chunk = 0;
    int rc = 0;
    while (offset < count) {
        chunk = count - offset;
        if (chunk > RK3588_SDHCI_PIO_MAX_BLOCKS)
            chunk = RK3588_SDHCI_PIO_MAX_BLOCKS;
        done = 0;
        if (chunk == 1) {
            rc = rk3588_sdhci_read_lba(&host, lba + offset, data + offset * 512u, &card.status,
                                       POLLS);
            if (!rc)
                done = 1;
        } else {
            rc = rk3588_sdhci_read_blocks(&host, lba + offset, chunk, data + offset * 512u,
                                          &card.status, POLLS, &done);
        }
        if (rc)
            break;
        struct rk3588_mmc_cmd cmd = {
            .index = 13, .argument = (uint32_t)card.rca << 16, .response_type = RK_MMC_R1};
        rc = rk3588_sdhci_command(&host, &cmd, POLLS);
        if (!rc && ((cmd.response[0] & 0xfdf94080u) || (cmd.response[0] & 0x1f00u) != 0x900u))
            rc = -4;
        if (rc)
            break;
        offset += chunk;
    }
    uint64_t elapsed = ticks() - start;
    if (rc) {
        hex("cmd18 failed lba ", lba + offset);
        hex("cmd18 chunk blocks ", chunk);
        hex("cmd18 prior blocks ", offset);
        hex("cmd18 failed rc ", (uint64_t)(int64_t)rc);
        hex("cmd18 pio blocks done ", done);
        hex("transfer mode ", hr16(0, 0x0c));
        hex("host control ", hr8(0, 0x28));
        hex("host control2 ", hr16(0, 0x3e));
        if (hr32(0, 0x30) & 0x00400000u)
            puts("cmd18 data end bit error\r\n");
        hex("auto cmd error ", hr16(0, 0x3c));
        hex("block count remaining ", hr16(0, 6));
        dump_host();
        card.stage = RK_CARD_RESET;
        return rc;
    }
    debug_hex("cmd18 segmented read ticks ", elapsed);
    return 0;
#endif
}
#endif

#if defined(RK3588_EMMC_WRITE_TEST) && RK3588_EMMC_WRITE_TEST
/* Verified runtime write implementation and legacy private test entry. */
#if EMMC_WL_SECTORS
static struct emmc_write_timing write_timing;
const struct emmc_write_timing *emmc_probe_write_timing(void) {
    return &write_timing;
}
#endif
#if EMMC_WL_FAST_VERIFY
/* 0x02150000 独立读回缓冲，保留 0x02130000 原始 USB 数据。
 * 与 0x02120000 描述符、0x02130000 数据及哨兵互不重叠。 */
#define VERIFY_DATA LM_EMMC_VERIFY_DATA
#if EMMC_WL_CACHE_VERIFY || EMMC_WL_TUNED_VERIFY
#include "verify_cache.h"
#endif
#if EMMC_WL_TUNED_VERIFY
/* 不开启 MMU/DCache，不使用 NEON；仅对固定、64B 对齐的 DDR 区操作。
 * 每轮完整处理64B，保持原始逐位取反及完整比较语义。 */
static void verify_poison_pairs(const volatile uint64_t *src, volatile uint64_t *dst,
                                unsigned bytes) {
    __asm__ volatile("1:\n\t"
                     "ldp x9, x10, [%[s], #0]\n\t"
                     "ldp x11, x12, [%[s], #16]\n\t"
                     "ldp x13, x14, [%[s], #32]\n\t"
                     "ldp x15, x16, [%[s], #48]\n\t"
                     "mvn x9, x9\n\tmvn x10, x10\n\tmvn x11, x11\n\tmvn x12, x12\n\t"
                     "mvn x13, x13\n\tmvn x14, x14\n\tmvn x15, x15\n\tmvn x16, x16\n\t"
                     "stp x9, x10, [%[d], #0]\n\t"
                     "stp x11, x12, [%[d], #16]\n\t"
                     "stp x13, x14, [%[d], #32]\n\t"
                     "stp x15, x16, [%[d], #48]\n\t"
                     "add %[s], %[s], #64\n\tadd %[d], %[d], #64\n\t"
                     "subs %w[n], %w[n], #64\n\tb.ne 1b"
                     : [s] "+&r"(src), [d] "+&r"(dst), [n] "+&r"(bytes)
                     :
                     : "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "cc", "memory");
}
/* 返回未完成的字节数；0 表示全部相同。非零定位到首次失败的64B。 */
static unsigned verify_compare_pairs(const volatile uint64_t *src, const volatile uint64_t *dst,
                                     unsigned bytes) {
    __asm__ volatile(
        "1:\n\t"
        "ldp x9, x10, [%[s], #0]\n\tldp x11, x12, [%[d], #0]\n\t"
        "eor x9, x9, x11\n\teor x10, x10, x12\n\torr x9, x9, x10\n\t"
        "ldp x11, x12, [%[s], #16]\n\tldp x13, x14, [%[d], #16]\n\t"
        "eor x11, x11, x13\n\teor x12, x12, x14\n\torr x9, x9, x11\n\torr x9, x9, x12\n\t"
        "ldp x11, x12, [%[s], #32]\n\tldp x13, x14, [%[d], #32]\n\t"
        "eor x11, x11, x13\n\teor x12, x12, x14\n\torr x9, x9, x11\n\torr x9, x9, x12\n\t"
        "ldp x11, x12, [%[s], #48]\n\tldp x13, x14, [%[d], #48]\n\t"
        "eor x11, x11, x13\n\teor x12, x12, x14\n\torr x9, x9, x11\n\torr x9, x9, x12\n\t"
        "cbnz x9, 2f\n\t"
        "add %[s], %[s], #64\n\tadd %[d], %[d], #64\n\t"
        "subs %w[n], %w[n], #64\n\tb.ne 1b\n\t2:"
        : [s] "+&r"(src), [d] "+&r"(dst), [n] "+&r"(bytes)
        :
        : "x9", "x10", "x11", "x12", "x13", "x14", "cc", "memory");
    return bytes;
}
#endif
static int verify_batch(uint32_t lba, unsigned count) {
    const volatile uint64_t *src = (const volatile uint64_t *)(uintptr_t)ADMA_DATA;
    volatile uint64_t *dst = (volatile uint64_t *)(uintptr_t)VERIFY_DATA;
    volatile uint32_t *desc = (volatile uint32_t *)(uintptr_t)ADMA_TABLE;
    if (count < 2 || count > 128 || adma_guard(ADMA_DATA, ADMA_BYTES, 0) ||
        adma_guard(VERIFY_DATA, ADMA_BYTES, 0))
        return -6;
    unsigned words = count * 64u;
    /* 预填逐字取反，避免残留或未完成 DMA 恰好等于源数据。
     * 部分请求额外保护紧邻尾部的64B。 */
    uint64_t verify_mark = ticks();
#if EMMC_WL_TUNED_VERIFY
#if EMMC_WL_CACHE_VERIFY
    struct verify_cache_state scope;
    if (verify_cache_enter(&scope))
        return -7;
#endif
    verify_poison_pairs(src, dst, count * 512u);
#if EMMC_WL_CACHE_VERIFY
    verify_cache_leave(&scope);
#endif
#else
    for (unsigned n = 0; n < words; ++n)
        dst[n] = ~src[n];
#endif
    if (count < 128)
        for (unsigned n = words; n < words + 8; ++n)
            dst[n] = 0xa5a5a5a5a5a5a5a5ull;
    adma_guard(ADMA_TABLE, 16, 1);
    if (rk3588_sdhci_adma_plan(desc, VERIFY_DATA, count))
        return -1;
    __asm__ volatile("dsb sy" ::: "memory");
    write_timing.fill = ticks() - verify_mark;
    verify_mark = ticks();
    int rc = rk3588_sdhci_adma_read(&host, lba, count, ADMA_TABLE, &card.status, POLLS);
    __asm__ volatile("dsb sy" ::: "memory");
    if (rc)
        return rc;
    if (adma_guard(ADMA_TABLE, 16, 0) || adma_guard(ADMA_DATA, ADMA_BYTES, 0) ||
        adma_guard(VERIFY_DATA, ADMA_BYTES, 0))
        return -6;
    if (count < 128)
        for (unsigned n = words; n < words + 8; ++n)
            if (dst[n] != 0xa5a5a5a5a5a5a5a5ull)
                return -6;
    if (speed_status())
        return -4;
    write_timing.readback = ticks() - verify_mark;
    verify_mark = ticks();
#if EMMC_WL_TUNED_VERIFY
#if EMMC_WL_CACHE_VERIFY
    if (verify_cache_enter(&scope))
        return -7;
#endif
    unsigned remain = verify_compare_pairs(src, dst, count * 512u);
#if EMMC_WL_CACHE_VERIFY
    verify_cache_leave(&scope);
#endif
    if (remain) {
        unsigned offset = count * 512u - remain;
        hex("verify mismatch lba ", lba + offset / 512u);
        hex("verify mismatch 64B offset ", offset % 512u);
        return -6;
    }
#else
    for (unsigned n = 0; n < words; ++n)
        if (dst[n] != src[n]) {
            hex("verify mismatch lba ", lba + n / 64u);
            hex("verify mismatch byte ", (n % 64u) * 8u);
            return -6;
        }
#endif
    write_timing.compare = ticks() - verify_mark;
    return 0;
}
#if EMMC_WL_DMA_EXT_CSD
/* 只在 HS200、总线空闲、缓存关闭时，用独立读回区读 CMD8。
 * 预填拒绝值，缺失 DMA 数据不能伪造合法写入策略。 */
static int write_policy_read_dma(void) {
    volatile uint8_t *d = (volatile uint8_t *)(uintptr_t)VERIFY_DATA;
    volatile uint32_t *dw = (volatile uint32_t *)(uintptr_t)VERIFY_DATA;
    volatile uint32_t *desc = (volatile uint32_t *)(uintptr_t)ADMA_TABLE;
    uint64_t el, sctlr;
    __asm__ volatile("mrs %0, CurrentEL; mrs %1, sctlr_el3" : "=r"(el), "=r"(sctlr));
    if (el != 12 || (sctlr & 5u) || adma_guard(VERIFY_DATA, ADMA_BYTES, 0) ||
        adma_guard(ADMA_DATA, ADMA_BYTES, 0))
        return -6;
    uint64_t start = ticks();
    for (unsigned n = 0; n < 128; ++n)
        dw[n] = 0xffffffffu;
    for (unsigned n = 128; n < 144; ++n)
        dw[n] = ADMA_MARK;
    adma_guard(ADMA_TABLE, 16, 1);
    if (rk3588_sdhci_adma_plan(desc, VERIFY_DATA, 1))
        return -1;
    __asm__ volatile("dsb sy" ::: "memory");
    write_timing.ext_prepare = ticks() - start;
    start = ticks();
    int rc = rk3588_sdhci_adma_ext_csd(&host, ADMA_TABLE, &card.status, POLLS);
    __asm__ volatile("dsb sy" ::: "memory");
    write_timing.ext_dma = ticks() - start;
    start = ticks();
    if (rc)
        return rc;
    if (adma_guard(VERIFY_DATA, ADMA_BYTES, 0) || adma_guard(ADMA_DATA, ADMA_BYTES, 0) ||
        adma_guard(ADMA_TABLE, 16, 0))
        return -6;
    for (unsigned n = 128; n < 144; ++n)
        if (dw[n] != ADMA_MARK)
            return -6;
    if ((d[179] & 7u) || (d[185] & 15u) != 2u || (d[33] & 1u) || d[192] != card.ext_csd[192] ||
        d[196] != card.ext_csd[196] || d[226] != card.ext_csd[226])
        return -6;
    for (unsigned n = 212; n < 216; ++n)
        if (d[n] != card.ext_csd[n])
            return -6;
    write_timing.ext_compare = ticks() - start;
    start = ticks();
    rc = speed_status();
    write_timing.policy_status = ticks() - start;
    return rc;
}
#endif
static int write_verify_selftest(void) {
    /* speed_test 最后一项为128块 LBA0 的 ADMA2/CMD17 对比，
     * ADMA_DATA 仍持有已验证参考数据。只读取，不写 Flash。 */
    adma_guard(VERIFY_DATA, ADMA_BYTES, 1);
#if EMMC_WL_CACHE_VERIFY
    /* 先用已验证的 LBA0 源数据证明缓存写回和重新读取正确。
     * 此处尚未启动 USB，整个测试只改 RAM。 */
    if (verify_cache_init()) {
        puts("ERROR: scoped MMU/cache prerequisites failed\r\n");
        return -7;
    }
    struct verify_cache_state scope;
    volatile uint64_t *d0 = (volatile uint64_t *)(uintptr_t)VERIFY_DATA;
    const volatile uint64_t *s0 = (const volatile uint64_t *)(uintptr_t)ADMA_DATA;
    if (verify_cache_enter(&scope))
        return -7;
    verify_poison_pairs(s0, d0, ADMA_BYTES);
    verify_cache_leave(&scope);
    for (unsigned n = 0; n < ADMA_BYTES / 8u; ++n)
        if (d0[n] != ~s0[n]) {
            puts("ERROR: cache clean / RAM readback mismatch\r\n");
            return -6;
        }
    /* 缓存开启时必须检测不同；关闭缓存写入相同数据，
     * 再次开启后必须读到新 RAM 内容而不是旧 cache line。 */
    if (verify_cache_enter(&scope))
        return -7;
    unsigned mismatch = verify_compare_pairs(s0, d0, ADMA_BYTES);
    verify_cache_leave(&scope);
    if (mismatch != ADMA_BYTES)
        return -6;
    for (unsigned n = 0; n < ADMA_BYTES / 8u; ++n)
        d0[n] = s0[n];
    __asm__ volatile("dsb sy" ::: "memory");
    if (verify_cache_enter(&scope))
        return -7;
    mismatch = verify_compare_pairs(s0, d0, ADMA_BYTES);
    verify_cache_leave(&scope);
    if (mismatch)
        return -6;
    puts("Scoped EL3 MMU/DCache: RAM coherency self-test PASS\r\n");
#endif
    int rc = verify_batch(0, 128);
#if EMMC_WL_TUNED_VERIFY
    /* 正反向验证比较函数：不同首、中、尾64B 必须被检出；
     * 仅修改独立读回 RAM，不写 eMMC。 */
    if (!rc) {
        volatile uint64_t *d = (volatile uint64_t *)(uintptr_t)VERIFY_DATA;
        const volatile uint64_t *s = (const volatile uint64_t *)(uintptr_t)ADMA_DATA;
        const unsigned index[] = {0, 4095, 8191};
        for (unsigned i = 0; i < 3; ++i) {
            unsigned n = index[i];
            d[n] ^= 1u;
#if EMMC_WL_CACHE_VERIFY
            __asm__ volatile("dsb sy" ::: "memory");
            if (verify_cache_enter(&scope)) {
                d[n] ^= 1u;
                return -7;
            }
#endif
            unsigned remain = verify_compare_pairs(s, d, ADMA_BYTES);
#if EMMC_WL_CACHE_VERIFY
            verify_cache_leave(&scope);
#endif
            if (remain != ADMA_BYTES - (n / 8u) * 64u)
                rc = -6;
            d[n] ^= 1u;
        }
        if (verify_compare_pairs(s, d, ADMA_BYTES))
            rc = -6;
    }
#endif
#if EMMC_WL_DMA_EXT_CSD
    if (!rc) {
        uint8_t reference[512];
        rc = rk3588_sdhci_ext_csd(&host, reference, &card.status, POLLS);
        if (!rc)
            rc = write_policy_read_dma();
        if (!rc) {
            const volatile uint8_t *d = (const volatile uint8_t *)(uintptr_t)VERIFY_DATA;
            const unsigned fields[] = {33, 179, 185, 192, 196, 212, 213, 214, 215, 226};
            for (unsigned n = 0; n < sizeof(fields) / sizeof(fields[0]); ++n)
                if (d[fields[n]] != reference[fields[n]])
                    rc = -6;
        }
        if (!rc)
            puts("EXT_CSD: ADMA2 policy self-test PASS\r\n");
    }
#endif
    if (!rc) {
        puts("Write verification: batch ADMA2 self-test PASS\r\n");
        return 0;
    }
    hex("verify buffer self-test failed rc ", (uint64_t)(int64_t)rc);
    dump_host();
    card.stage = RK_CARD_RESET;
    if (rk3588_sdhci_reset(&host, 6, 100000) || (hr32(0, 0x24) & 7u)) {
        puts("verify DMA stop failed; cold restart required\r\n");
        for (;;)
            __asm__ volatile("wfe");
    }
    hw16(0, 0x0c, 0);
    hw8(0, 0x28, hr8(0, 0x28) & (uint8_t)~0x18u);
    return rc;
}
#endif
#if EMMC_WL_TUNED_VERIFY
/* 最多16笔连续标准 wl 共享一次 EXT_CSD 检查。
 * 不跨任何其它 CBW、应用、复位/断开或错误。单核串行，
 * 当前 Loader 没有运行时 CMD6 修改卡配置的接口。 */
static unsigned write_policy_left;
void emmc_write_policy_invalidate(void) {
    write_policy_left = 0;
}
#if EMMC_WL_TUNED_VERIFY
/* Manual read-only experiment. The ordinary verify_batch path is unchanged.
 * All DMA runs with M=C=0; only CPU ownership permits WBWA mappings. */
static int cache_verify_scope(unsigned poison, unsigned *remain, uint64_t *elapsed) {
    struct verify_cache_state scope;
    const volatile uint64_t *src = (const volatile uint64_t *)(uintptr_t)ADMA_DATA;
    volatile uint64_t *dst = (volatile uint64_t *)(uintptr_t)VERIFY_DATA;
    uint64_t start = ticks(), oldpar, srcpar, dstpar, active;
    if (verify_cache_enter(&scope))
        return -7;
    __asm__ volatile("mrs %0,par_el1; mrs %1,sctlr_el3" : "=r"(oldpar), "=r"(active));
    __asm__ volatile("at s1e3r,%1; isb; mrs %0,par_el1"
                     : "=r"(srcpar)
                     : "r"((uintptr_t)src)
                     : "memory");
    __asm__ volatile("at s1e3r,%1; isb; mrs %0,par_el1"
                     : "=r"(dstpar)
                     : "r"((uintptr_t)dst)
                     : "memory");
    unsigned good = (active & 5u) == 5u && !(srcpar & 1u) && !(dstpar & 1u) &&
                    (srcpar >> 56) == 0xffu && (dstpar >> 56) == 0xffu &&
                    (srcpar & 0x0000fffffffff000ull) == ADMA_DATA &&
                    (dstpar & 0x0000fffffffff000ull) == VERIFY_DATA;
    if (good) {
        if (poison)
            verify_poison_pairs(src, dst, ADMA_BYTES);
        else
            *remain = verify_compare_pairs(src, dst, ADMA_BYTES);
    }
    __asm__ volatile("msr par_el1,%0; isb" ::"r"(oldpar) : "memory");
    verify_cache_leave(&scope);
    *elapsed = ticks() - start;
    return good ? 0 : -7;
}

int emmc_probe_cache_test(void) {
    const volatile uint64_t *src = (const volatile uint64_t *)(uintptr_t)ADMA_DATA;
    volatile uint64_t *dst = (volatile uint64_t *)(uintptr_t)VERIFY_DATA;
    volatile uint32_t *desc = (volatile uint32_t *)(uintptr_t)ADMA_TABLE;
    uint64_t wb_fill, wb_compare, nc_fill, nc_compare, elapsed;
    unsigned remain = ADMA_BYTES;
    int rc = -7;
    emmc_write_policy_invalidate();
    if (verify_cache_init() || adma_guard(ADMA_DATA, ADMA_BYTES, 0) ||
        adma_guard(VERIFY_DATA, ADMA_BYTES, 0))
        goto fail;
    puts("Cache eMMC: read-only LBA0..127, 64 KiB\r\n");
    rc = emmc_probe_read_blocks(0, 128, (uint8_t *)(uintptr_t)ADMA_DATA);
    if (rc)
        goto fail;
    rc = verify_batch(0, 128);
    if (rc)
        goto fail;
    nc_fill = write_timing.fill;
    nc_compare = write_timing.compare;
    rc = cache_verify_scope(1, &remain, &wb_fill);
    if (rc)
        goto fail;
    /* Observe all poison words from uncached RAM before any DMA overwrite. */
    rc = -6;
    for (unsigned i = 0; i < ADMA_BYTES / 8u; ++i)
        if (dst[i] != ~src[i])
            goto fail;
    if (adma_guard(ADMA_DATA, ADMA_BYTES, 0) || adma_guard(VERIFY_DATA, ADMA_BYTES, 0))
        goto fail;
    adma_guard(ADMA_TABLE, 16, 1);
    if (rk3588_sdhci_adma_plan(desc, VERIFY_DATA, 128))
        goto fail;
    loader_dsb();
    rc = rk3588_sdhci_adma_read(&host, 0, 128, ADMA_TABLE, &card.status, POLLS);
    loader_dsb();
    if (rc)
        goto fail;
    rc = -6;
    if (adma_guard(ADMA_TABLE, 16, 0) || adma_guard(ADMA_DATA, ADMA_BYTES, 0) ||
        adma_guard(VERIFY_DATA, ADMA_BYTES, 0) || speed_status())
        goto fail;
    rc = cache_verify_scope(0, &remain, &wb_compare);
    if (rc)
        goto fail;
    rc = -6;
    if (remain || verify_compare_pairs(src, dst, ADMA_BYTES))
        goto fail;
    const unsigned index[] = {0, 4095, 8191};
    for (unsigned i = 0; i < 3; ++i) {
        unsigned n = index[i];
        dst[n] ^= 1u;
        loader_dsb();
        int status = cache_verify_scope(0, &remain, &elapsed);
        dst[n] ^= 1u;
        loader_dsb();
        if (status || remain != ADMA_BYTES - (n / 8u) * 64u)
            goto fail;
    }
    if (cache_verify_scope(0, &remain, &elapsed) || remain || adma_guard(ADMA_TABLE, 16, 0) ||
        adma_guard(ADMA_DATA, ADMA_BYTES, 0) || adma_guard(VERIFY_DATA, ADMA_BYTES, 0))
        goto fail;
    dec("NC fill + descriptor ticks: ", nc_fill, "");
    dec("WB fill + scope ticks: ", wb_fill, "");
    dec("NC compare ticks: ", nc_compare, "");
    dec("WB compare + scope ticks: ", wb_compare, "");
    puts("Cache eMMC: poison writeback, DMA read, mismatch detection PASS\r\n");
    emmc_write_policy_invalidate();
    return 0;
fail:
    hex("Cache eMMC test failed rc ", (uint64_t)(int64_t)rc);
    card.stage = RK_CARD_RESET;
    emmc_write_policy_invalidate();
    if (rk3588_sdhci_reset(&host, 6, 100000) || (hr32(0, 0x24) & 7u)) {
        puts("Cache eMMC DMA stop failed; hardware RESET required\r\n");
        for (;;)
            __asm__ volatile("wfe");
    }
    hw16(0, 0x0c, 0);
    hw8(0, 0x28, hr8(0, 0x28) & (uint8_t)~0x18u);
    return rc ? rc : -6;
}
#endif
#endif
static int emmc_write_verified(uint32_t lba, unsigned count) {
    uint64_t el, sctlr;
    __asm__ volatile("mrs %0, CurrentEL; mrs %1, sctlr_el3" : "=r"(el), "=r"(sctlr));
    if (el != 12 || (sctlr & 5u) || card.stage != RK_CARD_COMPLETE || !(card.ocr & 0x40000000u) ||
        (card.ext_csd[179] & 7u) || (card.csd[3] & 0x3000u) || !count || count > 128 ||
        lba >= card.sectors || count > card.sectors - lba || adma_guard(ADMA_DATA, ADMA_BYTES, 0))
        return -1;
#if EMMC_WL_SECTORS
    uint64_t reset_start = ticks();
    write_timing = (struct emmc_write_timing){0};
    uint64_t mark = ticks();
    write_timing.timing_reset = mark - reset_start;
#endif
    uint8_t ext[512];
    int rc;
#if EMMC_WL_TUNED_VERIFY
    if (write_policy_left) {
        --write_policy_left;
        /* CMD23 在 CMD25 之前已检查 R1 错误与 READY/TRAN；
         * 多块复用配置时不重复 CMD13。单块没有 CMD23，仍检查。 */
#if EMMC_WL_COMPACT_POLICY
        if (count > 1)
            write_timing.policy_cmd23 = 1;
        else
#endif
        {
            uint64_t start = ticks();
            int ready = speed_status();
            write_timing.policy_status = ticks() - start;
            if (ready) {
                emmc_write_policy_invalidate();
                puts("write refused: card not ready\r\n");
                return -1;
            }
        }
        write_timing.policy_cached = 1;
    } else
#endif
    {
#if EMMC_WL_DMA_EXT_CSD
        rc = write_policy_read_dma();
        if (rc)
            goto write_failed;
#else
#if EMMC_WL_SECTORS
        uint64_t start = ticks();
#endif
        rc = rk3588_sdhci_ext_csd(&host, ext, &card.status, POLLS);
#if EMMC_WL_SECTORS
        write_timing.ext_dma = ticks() - start;
#endif
        if (rc || (ext[179] & 7u) || (ext[185] & 15u) != 2u || (ext[33] & 1u)) {
            puts("write test refused: EXT_CSD / cache / timing\r\n");
            return -1;
        }
#endif
#if EMMC_WL_TUNED_VERIFY
        write_policy_left = 15;
#endif
    }
#if EMMC_WL_SECTORS
    write_timing.policy = ticks() - mark;
    uint64_t descriptor_start = ticks();
#endif
    volatile uint32_t *desc = (volatile uint32_t *)(uintptr_t)ADMA_TABLE;
    const volatile uint8_t *src = (const volatile uint8_t *)(uintptr_t)ADMA_DATA;
    adma_guard(ADMA_TABLE, 16, 1);
    if (rk3588_sdhci_adma_plan(desc, ADMA_DATA, count))
        return -1;
    __asm__ volatile("dsb sy" ::: "memory");
#if EMMC_WL_SECTORS
    write_timing.descriptor = ticks() - descriptor_start;
    write_timing.prepare = ticks() - mark;
    mark = ticks();
#endif
    rc = rk3588_sdhci_adma_write(&host, lba, count, ADMA_TABLE, &card.status, POLLS);
    __asm__ volatile("dsb sy" ::: "memory");
#if EMMC_WL_SECTORS
    write_timing.program = ticks() - mark;
    mark = ticks();
#endif
    if (!rc && (adma_guard(ADMA_TABLE, 16, 0) || adma_guard(ADMA_DATA, ADMA_BYTES, 0)))
        rc = -6;
    if (!rc) {
        unsigned n;
        for (n = 0; n < 2000; ++n) {
            struct rk3588_mmc_cmd cmd = {
                .index = 13, .argument = (uint32_t)card.rca << 16, .response_type = RK_MMC_R1};
            rc = rk3588_sdhci_command(&host, &cmd, POLLS);
            if (rc || (cmd.response[0] & 0xfdf94080u)) {
                rc = rc ? rc : -4;
                break;
            }
            if ((cmd.response[0] & 0x1f00u) == 0x900u)
                break;
            delay(0, 1000);
        }
        if (n == 2000)
            rc = -2;
    }
#if EMMC_WL_SECTORS
    write_timing.ready = ticks() - mark;
    mark = ticks();
#endif
#if EMMC_WL_FAST_VERIFY
    if (!rc && count > 1)
        rc = verify_batch(lba, count);
    else
#endif
        for (unsigned n = 0; !rc && n < count; ++n) {
            rc = rk3588_sdhci_read_lba(&host, lba + n, ext, &card.status, POLLS);
            for (unsigned j = 0; !rc && j < 512; ++j)
                if (ext[j] != src[n * 512u + j])
                    rc = -6;
        }
#if EMMC_WL_SECTORS
    write_timing.verify = ticks() - mark;
#endif
    if (rc) {
#if EMMC_WL_DMA_EXT_CSD
    write_failed:
#endif
        hex("write failed lba ", lba);
        hex("write failed blocks ", count);
        hex("write test failed rc ", (uint64_t)(int64_t)rc);
        hex("adma error ", hr8(0, 0x54));
        dump_host();
        card.stage = RK_CARD_RESET;
        if (rk3588_sdhci_reset(&host, 6, 100000) || (hr32(0, 0x24) & 7u)) {
            puts("write DMA stop failed; cold restart required\r\n");
            for (;;)
                __asm__ volatile("wfe");
        }
        hw16(0, 0x0c, 0);
        hw8(0, 0x28, hr8(0, 0x28) & (uint8_t)~0x18u);
        puts("write state uncertain; restore from host backup after cold restart\r\n");
        return rc;
    }
    return 0;
}
#if LOADER_SELF_UPDATE
/* Dedicated fixed-slot installer, not an arbitrary LBA write API.
 * Caller has checked complete staged image CRC and guards. The body
 * is written/read back first, then the RLB1 header. Single slot:
 * interruption can invalidate the old image; MaskROM rescue required. */
static void update_put32(volatile uint8_t *p, uint32_t v) {
    for (unsigned i = 0; i < 4; ++i)
        p[i] = (uint8_t)(v >> (8 * i));
}
int emmc_probe_install_loader(const volatile uint8_t *image, unsigned size, uint32_t crc) {
    if ((uintptr_t)image != LM_STAGE_BASE || size < 512u || size > LM_LOADER_IMAGE_MAX ||
        size % 512u || card.sectors <= LM_LOADER_SLOT_LBA ||
        size / 512u > card.sectors - LM_LOADER_SLOT_LBA - 1u || image[0] != 0xdf ||
        image[1] != 0x4f || image[2] != 0x03 || image[3] != 0xd5 ||
        loader_crc32(image, size) != crc || adma_guard(ADMA_DATA, ADMA_BYTES, 0))
        return -1;
    volatile uint8_t *buf = (volatile uint8_t *)(uintptr_t)ADMA_DATA;
#if EMMC_WL_TUNED_VERIFY
    emmc_write_policy_invalidate();
#endif
    puts("Loader update: body write + readback\r\n");
    int rc = 0;
    for (unsigned off = 0; off < size;) {
        unsigned n = size - off > LM_TRANSFER_BYTES ? LM_TRANSFER_BYTES : size - off;
        for (unsigned i = 0; i < n; ++i)
            buf[i] = image[off + i];
        if (loader_crc32(buf, n) != loader_crc32(image + off, n)) {
            rc = -6;
            goto done;
        }
        rc = emmc_write_verified(LM_LOADER_SLOT_LBA + 1u + off / 512u, n / 512u);
        if (rc)
            goto done;
        off += n;
    }
    for (unsigned i = 0; i < 512; ++i)
        buf[i] = 0;
    update_put32(buf, 0x31424c52u);
    update_put32(buf + 4, 1u);
    update_put32(buf + 8, size);
    update_put32(buf + 12, crc);
    update_put32(buf + 16, 0xd5034fdfu);
    update_put32(buf + 20, loader_crc32(buf, 20));
    puts("Loader update: header write + readback\r\n");
    rc = emmc_write_verified(LM_LOADER_SLOT_LBA, 1u);
done:
#if EMMC_WL_TUNED_VERIFY
    emmc_write_policy_invalidate();
#endif
    if (!rc)
        puts("Loader update: RLB1 verified PASS\r\n");
    return rc;
}
#endif
int emmc_probe_write_test(uint32_t lba, unsigned count) {
    if (lba != EMMC_WRITE_TEST_LBA || (count != 1 && count != 4) || lba >= card.sectors ||
        4u > card.sectors - lba)
        return -1;
    hex("write test lba ", lba);
    hex("write test blocks ", count);
#if EMMC_WL_TUNED_VERIFY
    emmc_write_policy_invalidate();
#endif
    int rc = emmc_write_verified(lba, count);
#if EMMC_WL_TUNED_VERIFY
    emmc_write_policy_invalidate();
#endif
    if (!rc)
        puts("write test readback pass\r\n");
    return rc;
}
#if EMMC_WL_SECTORS
int emmc_probe_write_lba(uint32_t lba, unsigned count) {
    if (!emmc_write_window_ok(0, card.sectors, card.sectors, lba, count))
        return -1;
    int rc = emmc_write_verified(lba, count);
#if EMMC_WL_TUNED_VERIFY
    if (rc)
        emmc_write_policy_invalidate();
#endif
    return rc;
}
#endif
#endif

#if EMMC_ERASE_TEST
/* User-area erase: aligned requests, one physical group at a time. */
int emmc_probe_erase_lba(uint32_t lba, unsigned count) {
    uint64_t el, sctlr;
    __asm__ volatile("mrs %0, CurrentEL; mrs %1, sctlr_el3" : "=r"(el), "=r"(sctlr));
    unsigned group = emmc_probe_erase_group();
    if (el != 12 || (sctlr & 5u) || card.stage != RK_CARD_COMPLETE || !(card.ocr & 0x40000000u) ||
        (card.csd[3] & 0x3000u) ||
        !emmc_erase_user_ok(card.sectors, group, lba, count))
        return -1;
#if EMMC_WL_TUNED_VERIFY
    emmc_write_policy_invalidate();
#endif
    uint8_t ext[512];
    int rc = rk3588_sdhci_ext_csd(&host, ext, &card.status, POLLS);
    if (rc)
        goto failed;
    if ((ext[179] & 7u) || (ext[185] & 15u) != 2u || (ext[33] & 1u) || (ext[171] & 0x5u) ||
        emmc_erase_group(ext[175], ext[224]) != group || !ext[223] || speed_status())
        return -1;
    /* 保守上限：每组 ERASE_TIMEOUT_MULT * 300ms；给忙等待额外余量。
     * 控制器自身超时仍可能先触发，失败不重试。 */
    unsigned busy = (unsigned)ext[223] * 300000u + 1000000u;
    dec("Erase start LBA: ", lba, "");
    dec("Erase sectors: ", count, "");
    uint64_t start = ticks();
    for (unsigned offset = 0; offset < count; offset += group) {
        rc = rk3588_sdhci_erase(&host, lba + offset, lba + offset + group - 1u, card.rca,
                                &card.status, POLLS, busy);
        if (rc) {
            dec("Erase failed at LBA: ", lba + offset, "");
            goto failed;
        }
    }
    dec("Erase command completed: ", (ticks() - start) / 24000u, " ms");
    return 0;
failed:
    hex("erase failed rc ", (uint64_t)(int64_t)rc);
    hex("erase card status ", card.status);
    dump_host();
    card.stage = RK_CARD_RESET;
    if (rk3588_sdhci_reset(&host, 6, 100000) || (hr32(0, 0x24) & 7u)) {
        puts("erase state uncertain; cold restart required\r\n");
        for (;;)
            __asm__ volatile("wfe");
    }
    puts("erase failed; storage disabled, no retry\r\n");
    return rc;
}
#endif

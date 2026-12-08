/* SPDX-License-Identifier: GPL-2.0-only */
/* DDR 完成后，由自研 PIO 驱动读取 eMMC 用户区的独立 Loader 镜像。
 * 第一轮只验证 MaskROM 下载的 CODE471 自行读取/跳转，不修改 IDB。
 * 可信开发板固件；CRC32 用于完整性而非安全签名。 */
#include <stdint.h>
#include "loader_emmc.h"
#include "loader_memory_map.h"
#include "loader_platform.h"
#include "loader_log_stamp.h"

#define BOOT_LBA LM_LOADER_SLOT_LBA
#define LOAD_BASE LM_STAGE_BASE
#define LOAD_MAX LM_LOADER_IMAGE_MAX
#define MARK 0xa5a5a5a5u
#define MAGIC 0x31424c52u /* RLB1 */
extern int direct_usb_quiesce(void);

static void put(char c) {
    loader_uart_putc(c, 100000u, 0u);
}
static unsigned log_line_start = 1;
static void log(const char *s) {
    while (*s) {
        if (log_line_start && *s != '\r' && *s != '\n') {
            loader_log_stamp(put, loader_counter_ticks());
            log_line_start = 0;
        }
        if (*s == '\n')
            log_line_start = 1;
        put(*s++);
    }
}
static uint32_t le32(const uint8_t *p) {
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
void flash_boot_try(void) {
    uint8_t hdr[512] __attribute__((aligned(4)));
    log("\r\n[flashboot] PIO eMMC init\r\n");
    if (emmc_probe_identify())
        goto fail;
    log("[flashboot] PIO eMMC init complete\r\n");
    const struct rk3588_mmc_card *card = emmc_probe_card();
    if (!card || card->sectors <= BOOT_LBA)
        goto fail;
    if (emmc_probe_read_lba(BOOT_LBA, hdr))
        goto fail;
    if (le32(hdr) != MAGIC || le32(hdr + 4) != 1u || le32(hdr + 16) != 0xd5034fdfu ||
        le32(hdr + 20) != crc32(hdr, 20)) {
        log("[flashboot] no valid RLB1 header\r\n");
        return;
    }
    unsigned size = le32(hdr + 8), expected = le32(hdr + 12);
    if (size < 512u || size > LOAD_MAX || size % 512u ||
        size / 512u > card->sectors - BOOT_LBA - 1u)
        goto fail;
    volatile uint32_t *pre = (volatile uint32_t *)(LOAD_BASE - 64);
    volatile uint32_t *post = (volatile uint32_t *)(LOAD_BASE + LOAD_MAX);
    for (unsigned i = 0; i < 16; ++i)
        pre[i] = post[i] = MARK;
    uint8_t *image = (uint8_t *)LOAD_BASE;
    log("[flashboot] OS payload read begin\r\n");
    for (unsigned off = 0; off < size; off += 512u)
        if (emmc_probe_read_lba(BOOT_LBA + 1u + off / 512u, image + off))
            goto fail;
    __asm__ volatile("dsb sy" ::: "memory");
    log("[flashboot] OS payload read complete\r\n");
    for (unsigned i = 0; i < 16; ++i)
        if (pre[i] != MARK || post[i] != MARK)
            goto fail;
    if (le32(image) != 0xd5034fdfu || crc32(image, size) != expected)
        goto fail;
    log("[flashboot] CODE472 CRC32 PASS; direct jump\r\n");
    if (direct_usb_quiesce())
        goto fail;
    /* Only actual persistent eMMC handoff advertises expanded boot support. */
    __asm__ volatile("dsb sy; ic iallu; dsb sy; isb; mov x0,%0; mov x1,%1; br %2" ::"r"(
                         (uint64_t)LM_BOOT_COOKIE),
                     "r"((uint64_t)LOAD_MAX), "r"((uint64_t)LOAD_BASE)
                     : "x0", "x1", "memory");
    __builtin_unreachable();
fail:
    log("[flashboot] read/verify/handoff failed\r\n");
}

#ifndef RK3588_SDHCI_H
#define RK3588_SDHCI_H
#include <stdint.h>

/* 回调偏移相对于 0xfe2e0000；访问宽度必须与 SDHCI 寄存器一致。 */
struct rk3588_sdhci_io {
    void *ctx;
    uint8_t (*read8)(void *, uint32_t);
    uint16_t (*read16)(void *, uint32_t);
    uint32_t (*read32)(void *, uint32_t);
    void (*write8)(void *, uint32_t, uint8_t);
    void (*write16)(void *, uint32_t, uint16_t);
    void (*write32)(void *, uint32_t, uint32_t);
    void (*delay_us)(void *, uint32_t);
};

enum rk3588_mmc_response { RK_MMC_NONE = 0, RK_MMC_R1, RK_MMC_R1B, RK_MMC_R2, RK_MMC_R3 };

struct rk3588_mmc_cmd {
    unsigned index;
    uint32_t argument;
    enum rk3588_mmc_response response_type;
    uint32_t response[4]; /* R2 按最高有效字至最低有效字排列。 */
    uint32_t irq_status;
};

struct rk3588_sdhci_caps {
    uint16_t version;
    uint32_t caps, caps1;
};

/* -1 参数错误，-2 超时，-3 控制器报告错误；失败后不自动重试。 */
int rk3588_sdhci_reset(const struct rk3588_sdhci_io *, uint8_t mask, unsigned polls);
int rk3588_sdhci_caps(const struct rk3588_sdhci_io *, struct rk3588_sdhci_caps *);
int rk3588_sdhci_command(const struct rk3588_sdhci_io *, struct rk3588_mmc_cmd *, unsigned polls);
/* CMD8 读取 EXT_CSD；-4 表示卡 R1 错误。失败时缓冲内容不可用。 */
int rk3588_sdhci_ext_csd(const struct rk3588_sdhci_io *, uint8_t data[512], uint32_t *status,
                         unsigned polls);
/* CMD17：仅供已识别的高容量 eMMC 用户区单扇区读取。 */
int rk3588_sdhci_read_lba(const struct rk3588_sdhci_io *, uint32_t lba, uint8_t data[512],
                          uint32_t *status, unsigned polls);
/* RK35xx 低于 HS200 时的 PIO 多块限制，见 U-Boot rockchip_sdhci.c。 */
#define RK3588_SDHCI_PIO_MAX_BLOCKS 4u
/* CMD23 + CMD18，2..4 个扇区，缓冲至少 count*512 字节。
 * 仅已识别高容量卡用户区；失败后缓冲不可用，不自动重试。 */
int rk3588_sdhci_read_blocks(const struct rk3588_sdhci_io *, uint32_t lba, unsigned count,
                             uint8_t *data, uint32_t *status, unsigned polls, unsigned *done);
/* ADMA2 32-bit，最多 128 块；两个 8 字节描述符。 */
int rk3588_sdhci_adma_plan(volatile uint32_t desc[4], uint32_t addr, unsigned count);
int rk3588_sdhci_adma_read(const struct rk3588_sdhci_io *, uint32_t lba, unsigned count,
                           uint32_t table, uint32_t *status, unsigned polls);
/* CMD8 单块 ADMA2；调用者准备512B描述符及独占缓冲。 */
int rk3588_sdhci_adma_ext_csd(const struct rk3588_sdhci_io *, uint32_t table, uint32_t *status,
                              unsigned polls);
#if defined(EMMC_ERASE_TEST) && EMMC_ERASE_TEST
int rk3588_sdhci_erase(const struct rk3588_sdhci_io *, uint32_t start, uint32_t end, uint16_t rca,
                       uint32_t *status, unsigned polls, unsigned busy_polls);
#endif
/* CMD21 硬件调谐，仅 8-bit HS200。失败不自动回退。 */
int rk3588_sdhci_tune_hs200(const struct rk3588_sdhci_io *, unsigned polls, unsigned *loops);
#if defined(RK3588_EMMC_WRITE_TEST) && RK3588_EMMC_WRITE_TEST
int rk3588_sdhci_adma_write(const struct rk3588_sdhci_io *, uint32_t lba, unsigned count,
                            uint32_t table, uint32_t *status, unsigned polls);
#endif
#if defined(LOADER_FLASH_WRITE) && LOADER_FLASH_WRITE
int rk3588_sdhci_write_single(const struct rk3588_sdhci_io *,uint32_t lba,
                             const uint8_t data[512],uint32_t *status,unsigned polls);
#endif
#endif

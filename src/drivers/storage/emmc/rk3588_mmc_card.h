#ifndef RK3588_MMC_CARD_H
#define RK3588_MMC_CARD_H
#include "rk3588_sdhci.h"

enum rk3588_card_stage {
    RK_CARD_RESET = 1,
    RK_CARD_OCR,
    RK_CARD_CID,
    RK_CARD_RCA,
    RK_CARD_CSD,
    RK_CARD_SELECT,
    RK_CARD_STATUS,
    RK_CARD_EXT_CSD,
    RK_CARD_COMPLETE
};
struct rk3588_mmc_card {
    enum rk3588_card_stage stage;
    uint32_t ocr, cid[4], csd[4], status;
    uint16_t rca;
    uint8_t ext_csd[512];
    uint8_t ext_csd_rev, card_type, boot_size_mult;
    uint32_t sectors;
    uint64_t capacity_bytes, boot_partition_bytes;
};
/* 调用者必须已配置 SoC、SDHCI 电源、低频卡时钟和 1 bit 总线。
 * 仅支持高容量 eMMC，保持默认总线/速度，不发送 CMD6。
 * -4 卡响应错误；-5 不支持的容量或 EXT_CSD。
 * 阶段/状态留给诊断；失败时不使用容量，也不继续操作。 */
int rk3588_mmc_identify(const struct rk3588_sdhci_io *, struct rk3588_mmc_card *,
                        unsigned cmd_polls, unsigned ready_polls);
#endif

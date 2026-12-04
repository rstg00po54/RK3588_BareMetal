#include "rk3588_mmc_card.h"

#define R1_ERROR 0xfdf94080u

static int send(const struct rk3588_sdhci_io *io, struct rk3588_mmc_card *card, unsigned index,
                uint32_t arg, enum rk3588_mmc_response type, uint32_t *out, unsigned polls) {
    struct rk3588_mmc_cmd cmd = {.index = index, .argument = arg, .response_type = type};
    int rc = rk3588_sdhci_command(io, &cmd, polls);
    if (rc)
        return rc;
    if (type == RK_MMC_R1 || type == RK_MMC_R1B) {
        card->status = cmd.response[0];
        if (card->status & R1_ERROR)
            return -4;
    }
    if (out) {
        unsigned n = type == RK_MMC_R2 ? 4u : 1u;
        for (unsigned i = 0; i < n; ++i)
            out[i] = cmd.response[i];
    }
    return 0;
}

int rk3588_mmc_identify(const struct rk3588_sdhci_io *io, struct rk3588_mmc_card *card,
                        unsigned cmd_polls, unsigned ready_polls) {
    if (!io || !io->delay_us || !card || !cmd_polls || !ready_polls)
        return -1;
    *card = (struct rk3588_mmc_card){0};
    int rc;
#define STEP(stage_, index_, arg_, type_, out_)                                                    \
    do {                                                                                           \
        card->stage = (stage_);                                                                    \
        rc = send(io, card, (index_), (arg_), (type_), (out_), cmd_polls);                         \
        if (rc)                                                                                    \
            return rc;                                                                             \
    } while (0)
    STEP(RK_CARD_RESET, 0, 0, RK_MMC_NONE, 0);
    io->delay_us(io->ctx, 1000);
    /* 0xd200/0xd34c：CMD1 电压选择循环。这里采用固定高容量 OCR 请求。 */
    unsigned i;
    for (i = 0; i < ready_polls; ++i) {
        STEP(RK_CARD_OCR, 1, 0x40ff8080u, RK_MMC_R3, &card->ocr);
        if (card->ocr & 0x80000000u)
            break;
        io->delay_us(io->ctx, 100);
    }
    if (i == ready_polls)
        return -2;
    if (!(card->ocr & 0x40000000u))
        return -5;
    STEP(RK_CARD_CID, 2, 0, RK_MMC_R2, card->cid);
    card->rca = 1;
    uint32_t addr = (uint32_t)card->rca << 16;
    STEP(RK_CARD_RCA, 3, addr, RK_MMC_R1, 0);
    STEP(RK_CARD_CSD, 9, addr, RK_MMC_R2, card->csd);
    STEP(RK_CARD_SELECT, 7, addr, RK_MMC_R1B, 0);
    for (i = 0; i < ready_polls; ++i) {
        STEP(RK_CARD_STATUS, 13, addr, RK_MMC_R1, 0);
        if ((card->status & 0x1f00u) == 0x900u) /* ready + TRAN */
            break;
        io->delay_us(io->ctx, 100);
    }
    if (i == ready_polls)
        return -2;
    card->stage = RK_CARD_EXT_CSD;
    rc = rk3588_sdhci_ext_csd(io, card->ext_csd, &card->status, cmd_polls);
    if (rc)
        return rc;

    const uint8_t *e = card->ext_csd;
    uint32_t sectors =
        (uint32_t)e[212] | (uint32_t)e[213] << 8 | (uint32_t)e[214] << 16 | (uint32_t)e[215] << 24;
    if (!sectors)
        return -5;
    card->ext_csd_rev = e[192];
    card->card_type = e[196];
    card->boot_size_mult = e[226];
    card->sectors = sectors;
    card->capacity_bytes = (uint64_t)sectors * 512u;
    card->boot_partition_bytes = (uint64_t)e[226] * 128u * 1024u;
    card->stage = RK_CARD_COMPLETE;
    return 0;
#undef STEP
}

#include "rk3588_sdhci.h"

#define BLOCK_SIZE 0x04u
#define BLOCK_COUNT 0x06u
#define TRANSFER_MODE 0x0cu
#define DATA_PORT 0x20u
#define ARGUMENT 0x08u
#define COMMAND 0x0eu
#define RESPONSE 0x10u
#define PRESENT 0x24u
#define TIMEOUT_CONTROL 0x2eu
#define RESET 0x2fu
#define IRQ_STATUS 0x30u
#define CAPS 0x40u
#define CAPS1 0x44u
#define HOST_VERSION 0xfeu

static int valid(const struct rk3588_sdhci_io *io) {
    return io && io->read8 && io->read16 && io->read32 && io->write8 && io->write16 &&
           io->write32 && io->delay_us;
}

/* 原厂 0xe820：写入复位掩码后等待硬件清零。 */
int rk3588_sdhci_reset(const struct rk3588_sdhci_io *io, uint8_t mask, unsigned polls) {
    if (!valid(io) || !mask || (mask & ~7u) || !polls)
        return -1;
    io->write8(io->ctx, RESET, mask);
    for (unsigned i = 0; i < polls; ++i) {
        if (!(io->read8(io->ctx, RESET) & mask))
            return 0;
        io->delay_us(io->ctx, 1);
    }
    return -2;
}

int rk3588_sdhci_caps(const struct rk3588_sdhci_io *io, struct rk3588_sdhci_caps *out) {
    if (!valid(io) || !out)
        return -1;
    out->version = io->read16(io->ctx, HOST_VERSION);
    out->caps = io->read32(io->ctx, CAPS);
    out->caps1 = io->read32(io->ctx, CAPS1);
    return 0;
}

/* 仅开放识别命令及易失 BUS_WIDTH / HS_TIMING 切换；禁止其他 CMD6 参数。 */
static int allowed(const struct rk3588_mmc_cmd *cmd) {
    switch (cmd->index) {
        case 0:
            return cmd->response_type == RK_MMC_NONE && cmd->argument == 0;
        case 1:
            return cmd->response_type == RK_MMC_R3;
        case 2:
            return cmd->response_type == RK_MMC_R2 && cmd->argument == 0;
        case 3:
            return cmd->response_type == RK_MMC_R1;
        case 6:
            return cmd->response_type == RK_MMC_R1B &&
                   (cmd->argument == 0x03b70200u || cmd->argument == 0x03b90100u ||
                    cmd->argument == 0x03b90200u
#if defined(EMMC_ERASE_TEST) && EMMC_ERASE_TEST
                    || cmd->argument == 0x03af0100u
#endif
                   );
        case 7:
            return cmd->response_type == RK_MMC_R1B;
        case 9:
            return cmd->response_type == RK_MMC_R2;
        case 13:
            return cmd->response_type == RK_MMC_R1;
        case 23:
            return cmd->response_type == RK_MMC_R1 && cmd->argument >= 2 && cmd->argument <= 128u;
#if defined(EMMC_ERASE_TEST) && EMMC_ERASE_TEST
        case 35:
        case 36:
            return cmd->response_type == RK_MMC_R1;
        case 38:
            return cmd->response_type == RK_MMC_R1B && cmd->argument == 0;
#endif
        default:
            return 0;
    }
}

/* 0xe3d4：136 位响应按字节补齐；SDHCI 不返回最末 CRC 字节。 */
static void response(const struct rk3588_sdhci_io *io, struct rk3588_mmc_cmd *cmd) {
    if (cmd->response_type == RK_MMC_NONE)
        return;
    if (cmd->response_type != RK_MMC_R2) {
        cmd->response[0] = io->read32(io->ctx, RESPONSE);
        return;
    }
    for (unsigned i = 0; i < 4; ++i) {
        uint32_t off = RESPONSE + (3u - i) * 4u;
        cmd->response[i] = io->read32(io->ctx, off) << 8;
        if (i != 3)
            cmd->response[i] |= io->read8(io->ctx, off - 1);
    }
}

int rk3588_sdhci_command(const struct rk3588_sdhci_io *io, struct rk3588_mmc_cmd *cmd,
                         unsigned polls) {
    static const uint16_t flags[] = {0, 0x1a, 0x1b, 0x09, 0x02};
    if (!valid(io) || !cmd || !polls || !allowed(cmd))
        return -1;

    for (unsigned i = 0; i < 4; ++i)
        cmd->response[i] = 0;
    cmd->irq_status = 0;
    unsigned i;
    /* 原厂 e89c..e924 等待 inhibit；本实现对 R1b 也检查 DAT inhibit。 */
    uint32_t inhibit = cmd->response_type == RK_MMC_R1B ? 3u : 1u;
    for (i = 0; i < polls; ++i) {
        if (!(io->read32(io->ctx, PRESENT) & inhibit))
            break;
        io->delay_us(io->ctx, 1);
    }
    if (i == polls)
        return -2;

    io->write32(io->ctx, IRQ_STATUS, 0xffffffffu);
    if (cmd->response_type == RK_MMC_R1B)
        io->write8(io->ctx, TIMEOUT_CONTROL, 0x0e);
    io->write32(io->ctx, ARGUMENT, cmd->argument);
    io->write16(io->ctx, COMMAND, (uint16_t)((cmd->index << 8) | flags[cmd->response_type]));

    for (i = 0; i < polls; ++i) {
        cmd->irq_status |= io->read32(io->ctx, IRQ_STATUS);
        if (cmd->irq_status & 0xffff8000u) {
            io->write32(io->ctx, IRQ_STATUS, cmd->irq_status);
            return -3;
        }
        if (cmd->irq_status & 1u)
            break;
        io->delay_us(io->ctx, 1);
    }
    if (i == polls)
        return -2;
    response(io, cmd);
    io->write32(io->ctx, IRQ_STATUS, 1);
    /* R1b 的忙等待是标准 SDHCI 简化实现，非原厂完整 DMA 路径。 */
    if (cmd->response_type == RK_MMC_R1B) {
        for (i = 0; i < polls; ++i) {
            cmd->irq_status |= io->read32(io->ctx, IRQ_STATUS);
            if (cmd->irq_status & 0xffff8000u) {
                io->write32(io->ctx, IRQ_STATUS, cmd->irq_status);
                return -3;
            }
            if ((cmd->irq_status & 2u) || !(io->read32(io->ctx, PRESENT) & 2u)) {
                if (cmd->irq_status & 2u)
                    io->write32(io->ctx, IRQ_STATUS, 2);
                return 0;
            }
            io->delay_us(io->ctx, 1);
        }
        return -2;
    }
    return 0;
}

/* 原厂 d0b4..d10c 构造 CMD8/512 字节请求，ec10..ec88 为 PIO 数据路径。
 * 使用标准 SDHCI 单块 PIO，不依赖 DMA、DDR 对齐或原厂私有对象。 */
static int read_single(const struct rk3588_sdhci_io *io, uint8_t data[512], uint32_t *status,
                       unsigned polls, unsigned index, uint32_t arg) {
    if (!valid(io) || !data || !status || !polls)
        return -1;
    *status = 0;
    unsigned i;
    for (i = 0; i < polls; ++i) {
        if (!(io->read32(io->ctx, PRESENT) & 3u))
            break;
        io->delay_us(io->ctx, 1);
    }
    if (i == polls)
        return -2;

    io->write32(io->ctx, IRQ_STATUS, 0xffffffffu);
    io->write8(io->ctx, TIMEOUT_CONTROL, 0x0e);
    io->write16(io->ctx, BLOCK_SIZE, 512);
    io->write16(io->ctx, BLOCK_COUNT, 1);
    io->write16(io->ctx, TRANSFER_MODE, 0x10u); /* 单块、读、PIO */
    io->write32(io->ctx, ARGUMENT, arg);
    io->write16(io->ctx, COMMAND, (uint16_t)((index << 8) | 0x3au)); /* R1 + DATA_PRESENT */

    unsigned words = 0;
    int cmd_done = 0, data_done = 0;
    for (i = 0; i < polls; ++i) {
        uint32_t irq = io->read32(io->ctx, IRQ_STATUS);
        if (irq & 0xffff8000u) {
            io->write32(io->ctx, IRQ_STATUS, irq);
            return -3;
        }
        if (irq & 1u) {
            *status = io->read32(io->ctx, RESPONSE);
            io->write32(io->ctx, IRQ_STATUS, 1);
            cmd_done = 1;
            if (*status & 0xfdf94080u)
                return -4;
        }
        if (irq & 0x20u) {
            if (words)
                return -3;
            io->write32(io->ctx, IRQ_STATUS, 0x20);
            for (; words < 128; ++words) {
                uint32_t v = io->read32(io->ctx, DATA_PORT);
                for (unsigned j = 0; j < 4; ++j)
                    data[4 * words + j] = (uint8_t)(v >> (8 * j));
            }
        }
        if (irq & 2u) {
            io->write32(io->ctx, IRQ_STATUS, 2);
            data_done = 1;
        }
        if (cmd_done && data_done)
            return words == 128 ? 0 : -3;
        io->delay_us(io->ctx, 1);
    }
    return -2;
}

int rk3588_sdhci_ext_csd(const struct rk3588_sdhci_io *io, uint8_t data[512], uint32_t *status,
                         unsigned polls) {
    return read_single(io, data, status, polls, 8, 0);
}

int rk3588_sdhci_read_lba(const struct rk3588_sdhci_io *io, uint32_t lba, uint8_t data[512],
                          uint32_t *status, unsigned polls) {
    return read_single(io, data, status, polls, 17, lba);
}

/* CMD23 + CMD18：有界块计数、PIO、不启用 DMA。
 * 失败后不重试；调用者必须停止存储访问并恢复硬件。 */
int rk3588_sdhci_read_blocks(const struct rk3588_sdhci_io *io, uint32_t lba, unsigned count,
                             uint8_t *data, uint32_t *status, unsigned polls, unsigned *done) {
    if (done)
        *done = 0;
    if (!valid(io) || !data || !status || !polls || count < 2 ||
        count > RK3588_SDHCI_PIO_MAX_BLOCKS || lba > UINT32_MAX - (count - 1))
        return -1;
    *status = 0;
    unsigned i;
    for (i = 0; i < polls; ++i) {
        if (!(io->read32(io->ctx, PRESENT) & 3u))
            break;
        io->delay_us(io->ctx, 1);
    }
    if (i == polls)
        return -2;
    /* 卡端预设块数；明确关闭 Auto CMD12/23，PIO 仅使用主机块计数。 */
    io->write8(io->ctx, 0x28, io->read8(io->ctx, 0x28) & (uint8_t)~0x18u);
    if (io->read8(io->ctx, 0x28) & 0x18u)
        return -3;
    io->write16(io->ctx, TRANSFER_MODE, 0);
    struct rk3588_mmc_cmd set_count = {.index = 23, .argument = count, .response_type = RK_MMC_R1};
    int rc = rk3588_sdhci_command(io, &set_count, polls);
    *status = set_count.response[0];
    if (rc)
        return rc;
    if ((*status & 0xfdf94080u) || (*status & 0x1f00u) != 0x900u)
        return -4;
    if (io->read32(io->ctx, PRESENT) & 3u)
        return -3;
    io->write32(io->ctx, IRQ_STATUS, 0xffffffffu);
    io->write8(io->ctx, TIMEOUT_CONTROL, 0x0e);
    io->write16(io->ctx, BLOCK_SIZE, 512);
    io->write16(io->ctx, BLOCK_COUNT, (uint16_t)count);
    io->write16(io->ctx, TRANSFER_MODE, 0x32u);
    io->write32(io->ctx, ARGUMENT, lba);
    io->write16(io->ctx, COMMAND, 0x123au);

    unsigned blocks = 0;
    int cmd_done = 0;
    for (i = 0; i < polls; ++i) {
        uint32_t irq = io->read32(io->ctx, IRQ_STATUS);
        if (irq & 0xffff8000u)
            return -3;
        if (irq & 1u) {
            *status = io->read32(io->ctx, RESPONSE);
            io->write32(io->ctx, IRQ_STATUS, 1);
            if (*status & 0xfdf94080u)
                return -4;
            cmd_done = 1;
        }
        if (cmd_done && blocks < count && (io->read32(io->ctx, PRESENT) & 0x800u)) {
            /* PRESENT_STATE 表示 FIFO 可读，不能只依赖边沿中断。 */
            /* 在读取 FIFO 前清除本块事件，避免丢失下一块的事件。 */
            io->write32(io->ctx, IRQ_STATUS, 0x20u);
            uint8_t *dst = data + blocks * 512u;
            for (unsigned w = 0; w < 128; ++w) {
                uint32_t v = io->read32(io->ctx, DATA_PORT);
                dst[4 * w] = (uint8_t)v;
                dst[4 * w + 1] = (uint8_t)(v >> 8);
                dst[4 * w + 2] = (uint8_t)(v >> 16);
                dst[4 * w + 3] = (uint8_t)(v >> 24);
            }
            ++blocks;
            if (done)
                *done = blocks;
            continue;
        }
        if (irq & 2u) {
            /* 必须完成全部预设块，且无控制器错误。 */
            if (!cmd_done || blocks != count || io->read16(io->ctx, BLOCK_COUNT) ||
                (io->read32(io->ctx, IRQ_STATUS) & 0xffff8000u) || io->read16(io->ctx, 0x3c))
                return -3;
            io->write32(io->ctx, IRQ_STATUS, 2u);
            for (unsigned j = 0; j < polls; ++j) {
                if (io->read32(io->ctx, IRQ_STATUS) & 0xffff8000u)
                    return -3;
                if (!(io->read32(io->ctx, PRESENT) & 7u))
                    return io->read16(io->ctx, 0x3c) ? -3 : 0;
                io->delay_us(io->ctx, 1);
            }
            return -2;
        }
        io->delay_us(io->ctx, 1);
    }
    return -2;
}

/* ADMA2 32-bit legacy descriptor: VALID + TRAN, END only on final entry.
 * 分成 <=32KiB 描述符，避免零长度编码及跨 128MiB 边界。 */
int rk3588_sdhci_adma_plan(volatile uint32_t desc[4], uint32_t addr, unsigned count) {
    if (!desc || (addr & 511u) || count < 1 || count > 128 ||
        addr > UINT32_MAX - (count * 512u - 1u) ||
        (addr >> 27) != ((addr + count * 512u - 1u) >> 27))
        return -1;
    unsigned first = count > 64 ? 64 : count;
    desc[0] = (first * 512u << 16) | (count == first ? 0x23u : 0x21u);
    desc[1] = addr;
    desc[2] = count > first ? ((count - first) * 512u << 16) | 0x23u : 0;
    desc[3] = count > first ? addr + first * 512u : 0;
    return 0;
}

/* 描述符由调用者准备并完成内存屏障。调用者保证物理地址及独占缓冲；
 * 错误时必须复位 CMD/DAT，禁止继续 DMA 或使用未完成的缓冲。 */
static int adma_read_transfer(const struct rk3588_sdhci_io *io, uint32_t lba, unsigned count,
                              uint32_t table, uint32_t *status, unsigned polls, unsigned ext_csd) {
    if (!valid(io) || !status || !polls ||
        (ext_csd ? count != 1 || lba != 0 : count < 2 || count > 128) ||
        lba > UINT32_MAX - (count - 1) || !table || (table & 63u) ||
        !(io->read32(io->ctx, CAPS) & 0x00080000u) || (io->read16(io->ctx, 0x3e) & 0x3c00u))
        return -1;
    *status = 0;
    unsigned i;
    for (i = 0; i < polls; ++i) {
        if (!(io->read32(io->ctx, PRESENT) & 7u))
            break;
        io->delay_us(io->ctx, 1);
    }
    if (i == polls)
        return -2;
    uint8_t control = io->read8(io->ctx, 0x28) & (uint8_t)~0x18u;
    io->write16(io->ctx, TRANSFER_MODE, 0);
    if (!ext_csd) {
        struct rk3588_mmc_cmd set_count = {
            .index = 23, .argument = count, .response_type = RK_MMC_R1};
        int rc = rk3588_sdhci_command(io, &set_count, polls);
        *status = set_count.response[0];
        if (rc)
            return rc;
        if ((*status & 0xfdf94080u) || (*status & 0x1f00u) != 0x900u)
            return -4;
        if (io->read32(io->ctx, PRESENT) & 7u)
            return -3;
    }

    io->write8(io->ctx, 0x28, control | 0x10u);
    if ((io->read8(io->ctx, 0x28) & 0x18u) != 0x10u)
        return -3;
    io->write32(io->ctx, IRQ_STATUS, 0xffffffffu);
    io->write8(io->ctx, TIMEOUT_CONTROL, 0x0e);
    io->write16(io->ctx, BLOCK_SIZE, 512);
    io->write16(io->ctx, BLOCK_COUNT, (uint16_t)count);
    io->write32(io->ctx, 0x58, table);
    /* V4 未启用，使用 32 位 ADMA 地址；不修改电压及总线时序。 */
    io->write16(io->ctx, TRANSFER_MODE, ext_csd ? 0x13u : 0x33u);
    io->write32(io->ctx, ARGUMENT, lba);
    io->write16(io->ctx, COMMAND, ext_csd ? 0x083au : 0x123au);
    unsigned completed = 0;
    for (i = 0; i < polls; ++i) {
        uint32_t irq = io->read32(io->ctx, IRQ_STATUS);
        if (irq & 0xffff8000u)
            return -3;
        if (irq & 1u) {
            *status = io->read32(io->ctx, RESPONSE);
            if (*status & 0xfdf94080u)
                return -4;
            io->write32(io->ctx, IRQ_STATUS, 1);
            completed |= 1u;
        }
        if (irq & 2u) {
            io->write32(io->ctx, IRQ_STATUS, 2);
            completed |= 2u;
        }
        if (completed == 3u && !(io->read32(io->ctx, PRESENT) & 7u)) {
            if (io->read16(io->ctx, BLOCK_COUNT) ||
                (io->read32(io->ctx, IRQ_STATUS) & 0xffff8000u) || io->read8(io->ctx, 0x54) ||
                io->read16(io->ctx, 0x3c))
                return -3;
            io->write16(io->ctx, TRANSFER_MODE, 0);
            io->write8(io->ctx, 0x28, control);
            return (io->read8(io->ctx, 0x28) & 0x18u) ? -3 : 0;
        }
        io->delay_us(io->ctx, 1);
    }
    return -2;
}

int rk3588_sdhci_adma_read(const struct rk3588_sdhci_io *io, uint32_t lba, unsigned count,
                           uint32_t table, uint32_t *status, unsigned polls) {
    return adma_read_transfer(io, lba, count, table, status, polls, 0);
}
int rk3588_sdhci_adma_ext_csd(const struct rk3588_sdhci_io *io, uint32_t table, uint32_t *status,
                              unsigned polls) {
    return adma_read_transfer(io, 0, 1, table, status, polls, 1);
}

/* SDHCI 硬件调谐：8bit CMD21，128字节由调谐电路处理，不读 FIFO。
 * 最多40次，等待 Buffer Read Ready，必须 EXEC_TUNING 清零且 TUNED_CLK 置位。 */
int rk3588_sdhci_tune_hs200(const struct rk3588_sdhci_io *io, unsigned polls, unsigned *loops) {
    if (loops)
        *loops = 0;
    if (!valid(io) || !polls || !(io->read8(io->ctx, 0x28) & 0x20u) ||
        (io->read16(io->ctx, 0x3e) & 0x0fu) != 0x0bu)
        return -1;
    if (io->read32(io->ctx, PRESENT) & 7u)
        return -3;
    uint32_t enable = io->read32(io->ctx, 0x34);
    uint16_t ctrl = io->read16(io->ctx, 0x3e);
    io->write8(io->ctx, 0x28, io->read8(io->ctx, 0x28) & (uint8_t)~0x18u);
    io->write32(io->ctx, IRQ_STATUS, 0xffffffffu);
    io->write32(io->ctx, 0x34, 0x20u | 0x017f8000u);
    io->write16(io->ctx, 0x3e, (ctrl & (uint16_t)~0x80u) | 0x40u);
    int rc = -4;
    for (unsigned n = 0; n < 40; ++n) {
        unsigned i;
        for (i = 0; i < polls; ++i) {
            if (!(io->read32(io->ctx, PRESENT) & 3u))
                break;
            io->delay_us(io->ctx, 1);
        }
        if (i == polls) {
            rc = -2;
            break;
        }
        io->write32(io->ctx, IRQ_STATUS, 0xffffffffu);
        io->write16(io->ctx, BLOCK_SIZE, 128);
        io->write16(io->ctx, BLOCK_COUNT, 1);
        io->write16(io->ctx, TRANSFER_MODE, 0x10);
        io->write32(io->ctx, ARGUMENT, 0);
        io->write16(io->ctx, COMMAND, 0x153au);
        if (loops)
            *loops = n + 1;
        for (i = 0; i < polls; ++i) {
            uint32_t irq = io->read32(io->ctx, IRQ_STATUS);
            if (irq & 0xffff8000u) {
                rc = -3;
                goto out;
            }
            if (irq & 0x20u) {
                io->write32(io->ctx, IRQ_STATUS, 0x20u);
                break;
            }
            io->delay_us(io->ctx, 1);
        }
        if (i == polls) {
            rc = -2;
            break;
        }
        ctrl = io->read16(io->ctx, 0x3e);
        if (!(ctrl & 0x40u)) {
            rc = (ctrl & 0x80u) ? 0 : -4;
            break;
        }
    }
out:
    if (rc)
        io->write16(io->ctx, 0x3e, io->read16(io->ctx, 0x3e) & (uint16_t)~0xc0u);
    else
        io->write32(io->ctx, IRQ_STATUS, 0xffffffffu);
    io->write32(io->ctx, 0x34, enable);
    io->write16(io->ctx, TRANSFER_MODE, 0);
    return rc;
}

#if defined(RK3588_EMMC_WRITE_TEST) && RK3588_EMMC_WRITE_TEST
/* 仅实验构建：CMD24 / CMD23+CMD25，DMA 从 DDR 读出数据。
 * 调用方检查卡状态、独占缓冲、写入窗口、缓存、读回；错误不重试。 */
int rk3588_sdhci_adma_write(const struct rk3588_sdhci_io *io, uint32_t lba, unsigned count,
                            uint32_t table, uint32_t *status, unsigned polls) {
    if (!valid(io) || !status || !polls || count < 1 || count > 128 ||
        lba > UINT32_MAX - (count - 1) || !table || (table & 63u) ||
        !(io->read32(io->ctx, CAPS) & 0x00080000u) ||
        (io->read16(io->ctx, 0x3e) & 0x3ccfu) != 0x8bu)
        return -1;
    *status = 0;
    unsigned i;
    for (i = 0; i < polls; ++i) {
        if (!(io->read32(io->ctx, PRESENT) & 7u))
            break;
        io->delay_us(io->ctx, 1);
    }
    if (i == polls)
        return -2;
    uint8_t control = io->read8(io->ctx, 0x28) & (uint8_t)~0x18u;
    io->write16(io->ctx, TRANSFER_MODE, 0);
    if (count > 1) {
        struct rk3588_mmc_cmd set_count = {
            .index = 23, .argument = count, .response_type = RK_MMC_R1};
        int rc = rk3588_sdhci_command(io, &set_count, polls);
        *status = set_count.response[0];
        if (rc)
            return rc;
        if ((*status & 0xfdf94080u) || (*status & 0x1f00u) != 0x900u)
            return -4;
        if (io->read32(io->ctx, PRESENT) & 7u)
            return -3;
    }
    io->write8(io->ctx, 0x28, control | 0x10u);
    if ((io->read8(io->ctx, 0x28) & 0x18u) != 0x10u)
        return -3;
    io->write32(io->ctx, IRQ_STATUS, 0xffffffffu);
    io->write8(io->ctx, TIMEOUT_CONTROL, 0x0e);
    io->write16(io->ctx, BLOCK_SIZE, 512);
    io->write16(io->ctx, BLOCK_COUNT, (uint16_t)count);
    io->write32(io->ctx, 0x58, table);
    /* DMA + 块计数；方向位清零，单块 CMD24 / 多块 CMD25。 */
    io->write16(io->ctx, TRANSFER_MODE, count == 1 ? 0x03u : 0x23u);
    io->write32(io->ctx, ARGUMENT, lba);
    io->write16(io->ctx, COMMAND, count == 1 ? 0x183au : 0x193au);
    unsigned completed = 0;
    for (i = 0; i < polls; ++i) {
        uint32_t irq = io->read32(io->ctx, IRQ_STATUS);
        if (irq & 0xffff8000u)
            return -3;
        if (irq & 1u) {
            *status = io->read32(io->ctx, RESPONSE);
            if (*status & 0xfdf94080u)
                return -4;
            io->write32(io->ctx, IRQ_STATUS, 1);
            completed |= 1u;
        }
        if (irq & 2u) {
            io->write32(io->ctx, IRQ_STATUS, 2);
            completed |= 2u;
        }
        if (completed == 3u && !(io->read32(io->ctx, PRESENT) & 7u)) {
            if (io->read16(io->ctx, BLOCK_COUNT) ||
                (io->read32(io->ctx, IRQ_STATUS) & 0xffff8000u) || io->read8(io->ctx, 0x54) ||
                io->read16(io->ctx, 0x3c))
                return -3;
            io->write16(io->ctx, TRANSFER_MODE, 0);
            io->write8(io->ctx, 0x28, control);
            return (io->read8(io->ctx, 0x28) & 0x18u) ? -3 : 0;
        }
        io->delay_us(io->ctx, 1);
    }
    return -2;
}
#endif

#if defined(EMMC_ERASE_TEST) && EMMC_ERASE_TEST
/* 普通 ERASE，非 TRIM/DISCARD/secure erase；end 为包含式 LBA。
 * CMD38 使用已有 R1b 等待，并额外验证 DAT idle 与 CMD13。 */
int rk3588_sdhci_erase(const struct rk3588_sdhci_io *io, uint32_t start, uint32_t end, uint16_t rca,
                       uint32_t *status, unsigned polls, unsigned busy_polls) {
    if (!valid(io) || !status || !polls || !busy_polls || !rca || end < start)
        return -1;
    if (io->read32(io->ctx, PRESENT) & 7u)
        return -3;
    if (io->read8(io->ctx, 0x28) & 0x18u)
        return -3;
    io->write16(io->ctx, TRANSFER_MODE, 0);
    const unsigned indices[] = {35, 36, 38};
    const uint32_t arguments[] = {start, end, 0};
    for (unsigned n = 0; n < 3; ++n) {
        struct rk3588_mmc_cmd cmd = {.index = indices[n],
                                     .argument = arguments[n],
                                     .response_type = n == 2 ? RK_MMC_R1B : RK_MMC_R1};
        int rc = rk3588_sdhci_command(io, &cmd, n == 2 ? busy_polls : polls);
        *status = cmd.response[0];
        if (rc)
            return rc;
        /* 包含 ERASE_RESET、WP_ERASE_SKIP、ERASE_SEQ_ERROR 等。 */
        if (*status & 0xffffa080u)
            return -4;
        if (n < 2 && ((*status & 0x1f00u) != 0x900u))
            return -4;
    }
    for (unsigned n = 0; n < busy_polls; ++n) {
        if (!(io->read32(io->ctx, PRESENT) & 7u)) {
            struct rk3588_mmc_cmd cmd = {
                .index = 13, .argument = (uint32_t)rca << 16, .response_type = RK_MMC_R1};
            int rc = rk3588_sdhci_command(io, &cmd, polls);
            *status = cmd.response[0];
            if (rc)
                return rc;
            if (*status & 0xffffa080u)
                return -4;
            if ((*status & 0x1f00u) == 0x900u)
                return 0;
        }
        io->delay_us(io->ctx, 1);
    }
    return -2;
}
#endif

#if defined(LOADER_FLASH_WRITE) && LOADER_FLASH_WRITE
/* CMD24, single block PIO, no DMA or automatic retry. */
int rk3588_sdhci_write_single(const struct rk3588_sdhci_io *io,uint32_t lba,
                             const uint8_t data[512],uint32_t *status,unsigned polls) {
    if(!valid(io)||!data||!status||!polls)return -1;
    *status=0;
    unsigned i;
    for(i=0;i<polls;++i){
        if(!(io->read32(io->ctx,PRESENT)&3u))break;
        io->delay_us(io->ctx,1);
    }
    if(i==polls)return -2;
    io->write32(io->ctx,IRQ_STATUS,0xffffffffu);
    io->write8(io->ctx,TIMEOUT_CONTROL,0x0e);
    io->write16(io->ctx,BLOCK_SIZE,512);
    io->write16(io->ctx,BLOCK_COUNT,1);
    io->write16(io->ctx,TRANSFER_MODE,0);
    io->write32(io->ctx,ARGUMENT,lba);
    io->write16(io->ctx,COMMAND,0x183au);
    int cmd_done=0, data_sent=0;
    for(i=0;i<polls;++i){
        uint32_t irq=io->read32(io->ctx,IRQ_STATUS);
        if(irq&0xffff8000u)return -3;
        if(irq&1u){
            *status=io->read32(io->ctx,RESPONSE);
            io->write32(io->ctx,IRQ_STATUS,1u);
            if((*status&0xfdf94080u)||(*status&0x1f00u)!=0x900u)return -4;
            cmd_done=1;
        }
        if(cmd_done&&!data_sent&&(irq&0x10u)){
            io->write32(io->ctx,IRQ_STATUS,0x10u);
            for(unsigned w=0;w<128;++w){
                const uint8_t *p=data+4*w;
                io->write32(io->ctx,DATA_PORT,(uint32_t)p[0]|(uint32_t)p[1]<<8|
                                              (uint32_t)p[2]<<16|(uint32_t)p[3]<<24);
            }
            data_sent=1;
        }
        if(irq&2u){
            if(!cmd_done||!data_sent)return -3;
            io->write32(io->ctx,IRQ_STATUS,2u);
            for(unsigned j=0;j<polls;++j){
                if(io->read32(io->ctx,IRQ_STATUS)&0xffff8000u)return -3;
                if(!(io->read32(io->ctx,PRESENT)&3u))return 0;
                io->delay_us(io->ctx,1);
            }
            return -2;
        }
        io->delay_us(io->ctx,1);
    }
    return -2;
}
#endif

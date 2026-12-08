#ifndef LOADER_EMMC_H
#define LOADER_EMMC_H
#include <stdint.h>
#include "rk3588_mmc_card.h"

/* CODE471 PIO 与 CODE472 resident 的存储服务边界。
 * 约定：返回 0 表示成功；读写权限仍由实现和调用方共同检查。
 * 可选服务仅在对应编译选项启用时提供，声明本身不启用功能。 */
int emmc_probe_identify(void);
int emmc_probe_bus8(void);
void emmc_log_summary(void);
const struct rk3588_mmc_card *emmc_probe_card(void);
int emmc_probe_read_lba(uint32_t lba, uint8_t data[512]);
int emmc_probe_read_blocks(uint32_t lba, unsigned count, uint8_t *data);
uint64_t emmc_probe_dma_ticks(void);
unsigned emmc_probe_erase_group(void);
int emmc_probe_erase_lba(uint32_t lba, unsigned count);
int emmc_probe_write_lba(uint32_t lba, unsigned count);
int emmc_probe_write_test(uint32_t lba, unsigned count);
int emmc_probe_install_loader(const volatile uint8_t *image, unsigned size, uint32_t crc);
int emmc_probe_cache_test(void);
#if defined(LOADER_FLASH_WRITE) && LOADER_FLASH_WRITE
int emmc_probe_write_boot_sector(uint32_t lba,const uint8_t data[512]);
#endif
#endif

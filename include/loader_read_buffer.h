#ifndef LOADER_READ_BUFFER_H
#define LOADER_READ_BUFFER_H
#include "loader_memory_map.h"
#ifndef EMMC_ADMA_FAST
#define EMMC_ADMA_FAST 0
#endif
/* 共享 DMA 路径使用已验证的 eMMC 物理缓冲；旧模式保留原 USB 缓冲。 */
#if EMMC_ADMA_FAST
#define LOADER_READ_BUF_ADDR LM_EMMC_ADMA_DATA
#else
#define LOADER_READ_BUF_ADDR LM_USB_LEGACY_READ
#endif
#define LOADER_READ_MAX_SECTORS 128u
#define LOADER_READ_BYTES (LOADER_READ_MAX_SECTORS * 512u)
#if LOADER_READ_BYTES != LM_TRANSFER_BYTES
#error "read transfer size mismatch"
#endif
#define LOADER_READ_MARK 0xa5a5a5a5u
#endif

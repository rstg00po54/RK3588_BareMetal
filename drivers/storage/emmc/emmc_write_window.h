#ifndef EMMC_WRITE_WINDOW_H
#define EMMC_WRITE_WINDOW_H
#include <stdint.h>
#ifndef EMMC_WL_SECTORS
#define EMMC_WL_SECTORS 0u
#endif
static inline int emmc_write_window_ok(uint32_t start, uint32_t size,
                                       uint32_t sectors, uint32_t lba, unsigned count) {
    return size && start < sectors && size <= sectors - start &&
           count && count <= 128 && lba >= start && lba - start < size &&
           count <= size - (lba - start);
}
#endif

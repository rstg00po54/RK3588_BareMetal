#ifndef EMMC_ERASE_WINDOW_H
#define EMMC_ERASE_WINDOW_H
#include <stdint.h>
#ifndef EMMC_ERASE_TEST
#define EMMC_ERASE_TEST 0
#endif
static inline unsigned emmc_erase_group(unsigned def, unsigned size) {
    return (def & 1u) && size && size <= 255u ? size * 1024u : 0;
}
static inline int emmc_erase_window_ok(uint32_t start, uint32_t capacity,
                                       unsigned group, uint32_t lba, unsigned count) {
    return group && group <= 65535u && start < capacity &&
           group <= capacity - start && start % group == 0 &&
           lba == start && count == group;
}
#endif

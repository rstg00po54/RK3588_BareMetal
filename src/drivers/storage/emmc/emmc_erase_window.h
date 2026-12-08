#ifndef EMMC_ERASE_WINDOW_H
#define EMMC_ERASE_WINDOW_H
#include <stdint.h>
#ifndef EMMC_ERASE_TEST
#define EMMC_ERASE_TEST 0
#endif
#ifndef EMMC_ERASE_FULL_USER
#define EMMC_ERASE_FULL_USER 0
#endif
static inline unsigned emmc_erase_group(unsigned def, unsigned size) {
    return (def & 1u) && size && size <= 255u ? size * 1024u : 0;
}
static inline int emmc_erase_full_ok(uint32_t capacity, unsigned group, uint32_t lba,
                                     unsigned count) {
    /* ef 使用 32768 扇区请求，容量按 MiB 表示；不允许隐式截断或扩张。 */
    return group && group <= 32768u && 32768u % group == 0 && capacity && capacity % 2048u == 0 &&
           capacity % group == 0 && count && count <= 32768u && count % group == 0 &&
           lba < capacity && lba % group == 0 && count <= capacity - lba;
}
/* Normal user-area erase; no scratch or whole-card geometry requirement.
 * Each request is aligned and fits the protocol's 16-bit sector count. */
static inline int emmc_erase_user_ok(uint32_t capacity, unsigned group,
                                    uint32_t lba, unsigned count) {
    return group && group <= 65535u && count && count <= 65535u &&
           lba < capacity && count <= capacity - lba &&
           lba % group == 0 && count % group == 0;
}
static inline int emmc_erase_window_ok(uint32_t start, uint32_t capacity, unsigned group,
                                       uint32_t lba, unsigned count) {
#if defined(LOADER_COLD_RW_TEST) && LOADER_COLD_RW_TEST
    /* The scratch contract is exactly 512 KiB, even if another card
     * reports a different physical erase-group geometry. */
    if (start != 65536u || group != 1024u || lba != 65536u || count != 1024u)
        return 0;
#endif
    if (EMMC_ERASE_FULL_USER)
        return start == 0 && emmc_erase_full_ok(capacity, group, lba, count);
    return group && group <= 65535u && start < capacity && group <= capacity - start &&
           start % group == 0 && lba == start && count == group;
}
#endif

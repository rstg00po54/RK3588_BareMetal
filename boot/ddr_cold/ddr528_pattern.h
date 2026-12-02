#ifndef DDR528_PATTERN_H
#define DDR528_PATTERN_H
#include <stdint.h>
#include <stddef.h>
#define DDR528_PATTERN_BASE ((uintptr_t)0x02000000UL)
#define DDR528_PATTERN_BYTES 4096U
struct ddr528_pattern_result {
    unsigned phase;
    uintptr_t address;
    uint32_t expected, actual;
};
/* All access callbacks return 1 on success, 0 on synchronous abort. */
int ddr528_pattern(int (*load)(uintptr_t, uint32_t *), int (*store)(uintptr_t, uint32_t),
                   struct ddr528_pattern_result *r);
#endif

#ifndef DDR_POST528_PHASE_MEM_H
#define DDR_POST528_PHASE_MEM_H
#include <stdint.h>
/* Bounded diagnostic only: four temporary 64-byte windows or the first
 * 256 bytes of the existing final scratch. Caller authorizes the phase. */
struct phase528_io {
    void *ctx;
    int (*read)(void *, uint64_t, uint32_t *);
    int (*write)(void *, uint64_t, uint32_t);
};
struct phase528_bank {
    unsigned count, bad, left16, right16;
    uint64_t first;
    uint32_t expected, actual;
};
struct phase528_result {
    struct phase528_bank bank[4];
    unsigned windows;
};
int phase528_mem_check(const struct phase528_io *, unsigned temporary, unsigned fresh,
                       uint32_t seed, struct phase528_result *);
#endif

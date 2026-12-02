#ifndef DDR_POST528_RANGE_H
#define DDR_POST528_RANGE_H
#include <stdint.h>
#include "post528_phase_mem.h"
/* Isolated cold-board diagnostic: low DDR only. No high addresses/MMIO. */
struct range528_result {
    uint64_t address;
    uint32_t expected, actual, reads, writes;
    unsigned phase;
};
int range528_allowed(uint64_t a);
int range528_pass(const struct phase528_io *, unsigned round, struct range528_result *);
#endif

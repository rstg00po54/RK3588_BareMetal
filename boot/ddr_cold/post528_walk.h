#ifndef DDR_POST528_WALK_H
#define DDR_POST528_WALK_H
#include <stdint.h>
/* Offline reference for the four temporary mapping windows. No physical
 * backend or access permission is supplied by this API. Return 0 from
 * callbacks on success; a nonzero callback result is terminal. */
struct post528_walk_io
{
    void *ctx;
    int (*write32)(void *, uint64_t, uint32_t);
    int (*read32)(void *, uint64_t, uint32_t *);
};
struct post528_walk_result
{
    unsigned channel, phase, index, writes, reads;
    uint64_t address;
    uint32_t expected, actual;
};
int post528_walk_reference(const struct post528_walk_io *, struct post528_walk_result *);
#endif

#ifndef DDR_MAP_H
#define DDR_MAP_H
#include <stdint.h>
typedef struct {
    uint32_t (*read)(void *, uint64_t);
    void (*write)(void *, uint64_t, uint32_t);
    void *ctx;
} map_io;
typedef struct {
    uint32_t g[4][27];
    uint32_t active[4], type, selector, table[7];
    uint64_t grf0, grf1, grf2;
} map_input;
uint64_t rank_capacity(const uint32_t *g, uint32_t rank, uint32_t type);
int channel_map(const map_io *io, const map_input *p);
#endif

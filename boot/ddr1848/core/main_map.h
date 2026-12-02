#ifndef MAIN_MAP_H
#define MAIN_MAP_H
#include "main_first.h"
/* Narrow v1.18 LP4/4X four-channel 4 GiB path, canonical H slots. This is
 * geometry-derived capacity, NOT measured memory or a usable physical range.
 * No final vendor handoff, no DRAM test. Any error after init requires reset. */
typedef struct
{
    unsigned stage;
    int error;
    uint64_t capacity;
    uint32_t selector;
} main_map_result;
typedef struct
{
    main_cold_result cold;
    main_map_result map;
} main_mapped_result;
int main_map_lp4_native(dfs_native *, uint64_t h, uint64_t r, main_map_result *);
int main_cold_mapped_native(dfs_native *, uint64_t h, uint64_t r, uint64_t p, uint64_t t,
                            unsigned type, main_mapped_result *);
#endif

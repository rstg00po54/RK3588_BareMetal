#ifndef MAIN_FIRST_H
#define MAIN_FIRST_H
#include "main_second.h"
/* Narrow first pass: caller supplies original H/R/P/T layout and platform data.
 * stage 0 validation, 1 parameter generation, 2 cold channel init, 3 probe,
 * 4 geometry committed. Any failure after hardware writes requires cold reset.
 * Unlike vendor, no channel degradation or retry. */
typedef struct
{
    unsigned stage, channel;
    uint32_t helper;
    int error;
} main_first_result;
int main_probe_native(dfs_native *, uint64_t h, uint64_t r, unsigned attempt, main_first_result *);
int main_first_native(dfs_native *, uint64_t h, uint64_t r, uint64_t p, uint64_t t, unsigned type,
                      main_first_result *);
typedef struct
{
    main_first_result first;
    main_second_result second;
} main_cold_result;
/* No memory mapping, no memory test, no platform setup or final handoff. */
int main_cold_lp4_native(dfs_native *, uint64_t h, uint64_t r, uint64_t p, uint64_t t,
                         unsigned type, main_cold_result *);
#endif

#ifndef MAIN_SECOND_H
#define MAIN_SECOND_H
#include "dfs_native.h"
/* Main cold-init second pass a870..a8c4, a98c..aad0, narrow LP4/4X 1848 MHz, H+100=0.
 * Callback receives the original nine arguments, including stack flag for 41b8.
 * No retry after a hardware error; caller must reset. */
typedef int (*main_helper9)(void *, uint32_t, const uint64_t[9]);
typedef struct
{
    const dfs_prepare_io *mem;
    void *ctx;
    main_helper9 call;
    uint64_t header;
} main_second_io;
typedef struct
{
    unsigned stage, ch;
    uint32_t helper, freq;
    int error;
} main_second_result;
int main_second_lp4(const main_second_io *, uint64_t h, uint64_t r, uint64_t p, uint64_t t,
                    main_second_result *);
/* Native parameters, training, adjustment and pulse. Outer channel init 89dc
 * and geometry reporting 6da4 remain explicit external callbacks. */
int main_second_native(dfs_native *, uint64_t h, uint64_t r, uint64_t p, uint64_t t,
                       main_helper9 external, void *ctx, main_second_result *);
/* report=NULL deliberately suppresses original channel geometry log (6da4). */
int main_second_cold_native(dfs_native *, uint64_t h, uint64_t r, uint64_t p, uint64_t t,
                            main_helper9 report, void *ctx, main_second_result *);
#endif

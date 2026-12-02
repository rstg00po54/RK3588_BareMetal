#ifndef DDR_RECORD_H
#define DDR_RECORD_H
#include "dfs_native.h"
#define DDR_RECORD_SIZE 184u
/* BF80 narrow LP4/4X 4GiB four-channel map. Writes caller-owned record only,
 * plus original per-channel auxiliary register writes when flag=1, dual Rank.
 * Not permission to use reported ranges or publish the vendor ATAG. */
int main_ddr_record_4g(dfs_native *, uint64_t h, uint64_t r, unsigned flag, uint8_t *out,
                       unsigned size);
#endif

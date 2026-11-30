#ifndef DDR_MAP528_H
#define DDR_MAP528_H
#include "probe528.h"
#define DDR528_SCRATCH_BASE ((uintptr_t)0x02000000UL)
#define DDR528_SCRATCH_SIZE 4096U
struct map528_result { unsigned step; uintptr_t addr; uint32_t expected, actual; };
/* Same cold run only. Publishes fixed board mapping, no DRAM access. */
int map528_publish(const struct cold_io *, const struct probe528_result *,
                   const struct first528_result *, unsigned post_mask,
                   struct map528_result *);
/* Destructive 4 KiB SRAM-hosted experiment only, after verified map.
 * No code execution from DRAM, no other addresses permitted. */
int map528_smoke(const struct cold_io *, struct map528_result *);
#endif

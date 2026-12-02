#ifndef EMMC_WRITE_PERF_H
#define EMMC_WRITE_PERF_H
#include <stdint.h>
#ifndef EMMC_WL_FAST_VERIFY
#define EMMC_WL_FAST_VERIFY 0
#endif
#ifndef EMMC_WL_TUNED_VERIFY
#define EMMC_WL_TUNED_VERIFY 0
#endif
#ifndef EMMC_WL_CACHE_VERIFY
#define EMMC_WL_CACHE_VERIFY 0
#endif
#ifndef EMMC_WL_DMA_EXT_CSD
#define EMMC_WL_DMA_EXT_CSD 0
#endif
#ifndef EMMC_WL_COMPACT_POLICY
#define EMMC_WL_COMPACT_POLICY 0
#endif
struct emmc_write_timing {
    uint64_t prepare, program, ready, verify;
    uint64_t fill, readback, compare, policy_cached, policy, descriptor;
    uint64_t ext_prepare, ext_dma, ext_compare, policy_status, policy_cmd23, timing_reset;
};
#if EMMC_WL_TUNED_VERIFY
void emmc_write_policy_invalidate(void);
#endif
const struct emmc_write_timing *emmc_probe_write_timing(void);
#endif

#ifndef VENDOR1848_MAIN_H
#define VENDOR1848_MAIN_H
#include "vendor1848_prefix.h"
#include "vendor1848_50bc.h"
#include "vendor1848_bridge.h"
#include "vendor1848_late_channel.h"
/* Offline composition only, default v1.18 four-channel 4GiB LPDDR4X.
 * Caller owns cold-state/access policy and must supply a separate DRAM
 * model with explicit approval of the temporary apertures. No physical
 * backend, usable-memory assertion, retry, or handoff publication. */
enum vendor1848_main_stage {
    V1848_MAIN_INVALID = 0,
    V1848_MAIN_PREFIX,
    V1848_MAIN_CONFIG,
    V1848_MAIN_MR5,
    V1848_MAIN_TEMPMAP,
    V1848_MAIN_APPROVE,
    V1848_MAIN_WALK,
    V1848_MAIN_LATE,
    V1848_MAIN_MAP,
    V1848_MAIN_MAPPED
};
typedef int (*vendor1848_map_approve)(void *, uint64_t h, uint64_t r,
                                      const struct vendor1848_50bc_result *);
struct vendor1848_main_result {
    enum vendor1848_main_stage stage;
    int error;
    unsigned ch, gates, trained;
    uint32_t mr5;
    vendor1848_result prefix;
    struct vendor1848_50bc_result tempmap;
    struct vendor1848_walk_result walk;
    struct vendor1848_late_result late[4];
    main_map_result map;
};
int vendor1848_main(dfs_native *, uint64_t workspace, unsigned size, const dfs_prepare_io *dram,
                    vendor1848_map_approve, void *approve_ctx, struct vendor1848_main_result *);
#endif

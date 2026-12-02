#ifndef VENDOR1848_BRIDGE_H
#define VENDOR1848_BRIDGE_H
#if __has_include("internal.h")
#include "internal.h"
#else
#include "dfs_native.h"
#endif
/* A250..A268; header points at vendor file offset 115d0. Length is
 * the actual accessible header byte count, not an untrusted header field. */
int vendor1848_vref_gates(const dfs_prepare_io *, uint64_t header, unsigned header_bytes,
                          uint32_t freq, unsigned *gates);
struct vendor1848_walk_result {
    unsigned stage, first_channel, first_phase, word, writes, reads, mismatches;
    uint32_t expected, observed;
    uint64_t first_bad;
};
/* ABE4..AC84, identity four-channel LP4X single-rank 1848, H+100=0.
 * Caller must establish original temporary map (after successful 50BC).
 * Explicit separate DRAM callbacks; NEVER call using raw physical access
 * without validating temporary map. Destructive to first 64 bytes of
 * each temporary aperture. No CED0/retry or final map publication. */
int vendor1848_walk(const dfs_prepare_io *, uint64_t h, uint64_t r, const dfs_prepare_io *dram,
                    struct vendor1848_walk_result *);
#endif

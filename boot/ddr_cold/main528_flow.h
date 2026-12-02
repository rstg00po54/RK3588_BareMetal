#ifndef DDR_MAIN528_FLOW_H
#define DDR_MAIN528_FLOW_H
#include "second528.h"
#include "post528_walk.h"
#include "post528_late.h"
#include "post528_finalize.h"
enum main528_stage {
    MAIN528_NONE,
    MAIN528_CLEAR,
    MAIN528_PROBE,
    MAIN528_SECOND,
    MAIN528_TRAIN,
    MAIN528_POST50,
    MAIN528_WALK,
    MAIN528_LATE,
    MAIN528_FINAL,
    MAIN528_DONE
};
struct main528_result {
    enum main528_stage stage;
    unsigned ch, trained_mask, late_mask, bypassed_mask;
    int rc;
    struct probe528_result probe;
    struct first528_result second;
    struct cold_ca_result ca;
    struct cold_mode8_result mode8;
    struct post528_walk_result walk;
    struct post528_late_result late;
    struct post528_finalize_result final;
};
/* Experimental callback-only entry. Not a physical DDR backend. Gate may
 * reject a phase before any of its I/O. Caller supplies actual payloads and
 * must enforce cold provenance, access permissions, and terminal faults. */
struct main528_platform {
    struct cold_io mmio;
    struct post528_walk_io memory;
    int (*gate)(void *, const struct main528_result *);
    post528_publish_bytes publish;
    void *ctx;
    const uint8_t *tags, *param;
    unsigned retain_zero_scores; /* opt-in experiment, default zero */
    unsigned skip_late_training; /* isolated fixed-528 A/B, not trained */
};
int main528_flow(const struct main528_platform *, unsigned polls, struct main528_result *);
#endif

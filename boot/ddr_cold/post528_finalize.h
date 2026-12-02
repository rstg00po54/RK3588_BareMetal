#ifndef DDR_POST528_FINALIZE_H
#define DDR_POST528_FINALIZE_H
#include "map528.h"
#include "post528_handoff.h"
/* Offline orchestration. Payload generation and physical-memory permission
 * checks remain the caller's responsibility. Any failure is terminal. */
typedef int (*post528_publish_bytes)(void *, uintptr_t, const uint8_t *, size_t);
struct post528_finalize_result {
    unsigned stage;
    struct map528_result map;
};
int post528_finalize_reference(const struct cold_io *, const struct probe528_result *,
                               const struct first528_result *, unsigned late_mask,
                               post528_publish_bytes, void *, const uint8_t tags[POST528_ATAG_SIZE],
                               const uint8_t param[POST528_PARAM_SIZE],
                               struct post528_finalize_result *);
#endif

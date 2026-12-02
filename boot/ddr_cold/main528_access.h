#ifndef DDR_MAIN528_ACCESS_H
#define DDR_MAIN528_ACCESS_H
#include "main528_flow.h"
/* Stage-specific observed-address policy. No physical permissions granted. */
struct main528_access {
    unsigned slot;
    unsigned rejected;
};
int main528_access_enter(struct main528_access *, enum main528_stage, unsigned ch);
int main528_access_allowed(const struct main528_access *, uintptr_t, unsigned write);
/* Temporary windows: only aligned 32-bit words in the first 64 bytes.
 * A separate platform must independently authorize actual memory access. */
int main528_access_walk(const struct main528_access *, uint64_t);
#endif

#ifndef ELECTRICAL_H
#define ELECTRICAL_H
#include <stdint.h>
/* Address spaces are separate. Commit polling is bounded for the offline API. */
struct electrical_io {
    void *ctx;
    uint32_t (*read)(void *, unsigned, uint32_t);
    void (*write)(void *, unsigned, uint32_t, uint32_t);
};
/* space 0=controller, 1=PHY. r: original 0x358-byte structure. */
int electrical_lp4(const struct electrical_io *io, uint32_t r[214], unsigned ch, unsigned bank,
                   unsigned mode, unsigned use_saved);
#endif

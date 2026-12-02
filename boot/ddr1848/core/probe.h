#ifndef PROBE_H
#define PROBE_H
#include <stdint.h>
/* First probe, LPDDR4/4X, <=532 MHz. No direct hardware access. */
struct probe_io
{
    void *ctx;
    uint32_t (*read)(void *, uint64_t);
    void (*write)(void *, uint64_t, uint32_t);
    int (*train)(void *, unsigned, unsigned);
    uint32_t (*mrr)(void *, unsigned, unsigned, unsigned);
    void (*mrw)(void *, unsigned, unsigned, unsigned, unsigned);
    void (*pulse)(void *, unsigned);
};
struct probe_state
{
    uint64_t b[4], phy[4];
    uint32_t active[4], g[4][27], type, freq, attempt;
};
int probe_lp4(const struct probe_io *, struct probe_state *);
int probe_lp4_checked(const struct probe_io *, struct probe_state *, int (*status)(void *));
#endif

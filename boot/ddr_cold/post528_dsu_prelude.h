#ifndef DDR_POST528_DSU_PRELUDE_H
#define DDR_POST528_DSU_PRELUDE_H
#include <stdint.h>
/* Isolated cold-board experiment. Match the four original 9a0 stores only.
 * All callbacks return zero on success. Never touches master/region policy
 * registers outside the four CON words. */
struct dsu528_io
{
    void *ctx;
    int (*read)(void *, uintptr_t, uint32_t *);
    int (*write)(void *, uintptr_t, uint32_t);
};
struct dsu528_state
{
    uint32_t saved[4];
    unsigned pending;
};
int dsu528_prelude_begin(const struct dsu528_io *, struct dsu528_state *);
int dsu528_prelude_restore(const struct dsu528_io *, struct dsu528_state *);
#endif

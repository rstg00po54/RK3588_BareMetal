/* Temporary secure-master diagnostic on an isolated, fresh bare-metal boot.
 * TF-A RK3588 secure_fw_master_init identifies DSU MST1 as secure.
 * Preserve all region controls, NS master policy, DDR firewall and storage.
 * Restore original policy after one read; a stalled bus requires cold reset. */
#include "cold_steps.h"
#define DSU 0xfe010000UL
#define SECURE_MASTER (DSU + 0x44)
int post528_dsu_secure(const struct cold_io *i, unsigned mask, int (*probe)(void)) {
    if (!i || !i->read || !i->write || !probe || mask != 15)
        return COLD_BAD_ARG;
    if (i->read(i->ctx, DSU) != 0xffff0000U)
        return COLD_BAD_ARG;
    for (unsigned j = 1; j < 16; j++)
        if (i->read(i->ctx, DSU + 4 * j) != 0)
            return COLD_BAD_ARG;
    if (i->read(i->ctx, DSU + 0x40) != 0xffffffffU || i->read(i->ctx, SECURE_MASTER) != 0xffffffffU)
        return COLD_BAD_ARG;
    for (unsigned j = 0; j < 4; j++)
        if (i->read(i->ctx, DSU + 0xf0 + 4 * j) != 0xffffU)
            return COLD_BAD_ARG;
    i->write(i->ctx, SECURE_MASTER, 0);
    int result = -8;
    if (i->read(i->ctx, SECURE_MASTER) == 0)
        result = probe() ? 1 : 0;
    i->write(i->ctx, SECURE_MASTER, 0xffffffffU);
    if (i->read(i->ctx, SECURE_MASTER) != 0xffffffffU)
        return -9;
    return result;
}

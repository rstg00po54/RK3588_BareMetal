#include "vendor1848_main.h"
#define STEP(st, expr)                                                                             \
    do                                                                                             \
    {                                                                                              \
        out->stage = (st);                                                                         \
        out->error = (expr);                                                                       \
        if (out->error)                                                                            \
            return out->error;                                                                     \
    } while (0)
#define R(a) io->read(io->ctx, (a))
#define Q(a) io->read64(io->ctx, (a))
int vendor1848_main(dfs_native *s, uint64_t w, unsigned size, const dfs_prepare_io *dram,
                    vendor1848_map_approve approve, void *ctx, struct vendor1848_main_result *out)
{
    if (!out)
        return -1;
    *out = (struct vendor1848_main_result){.ch = 4};
    if (!s || !s->base || !s->base->read || !s->base->write || !s->base->read64 || !s->delay ||
        !s->polls || s->ref_hz != 24000000u || !w || (w & 15) || size < SRAM_WORK_SIZE ||
        w > UINT64_MAX - SRAM_WORK_SIZE || !dram || dram == s->base || !dram->read ||
        !dram->write || !approve)
        return out->error = -1;
    const dfs_prepare_io *io = s->base;
    uint64_t h = w + SRAM_H_OFF, r = w + SRAM_R_OFF;
    STEP(V1848_MAIN_PREFIX, vendor1848_prefix(s, w, size, &out->prefix));
    out->stage = V1848_MAIN_CONFIG;
    /* The original ab0c MR5 read, ab40 temporary map and abe4 memory test
  * apply on this default path. Reject other config branches instead of
  * silently approximating their diagnostic, retry or late sequences. */
    if (out->prefix.stage != 5 || s->header != w || R(h + 0xf8) || R(h + 0x100) ||
        R(r + 0x1b0) != 1848 || R(r + 0x1b4) != 8 || R(w + 8) != 0x080d0000u ||
        R(w + 0x40) != 0x0d680000u || Q(h) != 0xf7000000ull)
        return out->error = -2;
    STEP(V1848_MAIN_CONFIG, vendor1848_vref_gates(io, w, 0x194, 1848, &out->gates));
    if (out->gates != 3)
        return out->error = -2;
    uint64_t a[6] = {Q(h), 1, 5, 8}, v = 0;
    STEP(V1848_MAIN_MR5, dfs_native_call(s, 0x2dd8, a, &v));
    out->mr5 = (uint32_t)v;
    STEP(V1848_MAIN_TEMPMAP, vendor1848_50bc(s, h, r, &out->tempmap));
    if (out->tempmap.stage != 7)
        return out->error = -2;
    STEP(V1848_MAIN_APPROVE, approve(ctx, h, r, &out->tempmap));
    STEP(V1848_MAIN_WALK, vendor1848_walk(io, h, r, dram, &out->walk));
    if (out->walk.stage != 2 || out->walk.mismatches)
        return out->error = -2;
    /* a23c stores R in an original global pointer; relocated native modules
  * receive R explicitly. No absolute vendor scratch-pointer writes. */
    for (unsigned ch = 0; ch < 4; ch++)
    {
        out->ch = ch;
        STEP(V1848_MAIN_LATE, vendor1848_late_channel(s, h, r, ch, out->gates, &out->late[ch]));
        if (out->late[ch].stage != V1848_DONE)
            return out->error = -2;
        out->trained++;
    }
    out->ch = 4;
    /* bit23 of default config is zero: b1b8 takes b4e0 -> bb34. */
    STEP(V1848_MAIN_MAP, main_map_lp4_native(s, h, r, &out->map));
    if (out->map.stage != 3 || out->map.capacity != 0x100000000ull)
        return out->error = -2;
    out->stage = V1848_MAIN_MAPPED;
    return 0;
}
#undef STEP
#undef R
#undef Q

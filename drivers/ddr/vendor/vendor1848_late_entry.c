#include "vendor1848_late_entry.h"
#if __has_include("internal.h")
#include "internal.h"
#else
#include "dfs_post.h"
#endif
#if __has_include("internal.h")
#include "internal.h"
#else
#include "training_high_dispatch.h"
#endif
struct ctx {
    dfs_native *s;
    uint64_t ctl, phy;
};
static uint32_t rd(void *v, unsigned sp, uint32_t o) {
    struct ctx *c = v;
    return c->s->base->read(c->s->base->ctx, (sp ? c->phy : c->ctl) + o);
}
static void wr(void *v, unsigned sp, uint32_t o, uint32_t x) {
    struct ctx *c = v;
    c->s->base->write(c->s->base->ctx, (sp ? c->phy : c->ctl) + o, x);
}
static void delay(void *v, uint32_t us) {
    struct ctx *c = v;
    c->s->delay(c->s->base->ctx, us);
}
int vendor1848_late_entry(dfs_native *s, uint64_t h, uint64_t r, unsigned ch,
                          struct vendor1848_late_entry_result *out) {
    if (!out)
        return -1;
    *out = (struct vendor1848_late_entry_result){0};
    if (!s || !s->base || !s->base->read || !s->base->write || !s->base->read64 || !s->delay ||
        !s->polls || !s->header || s->ref_hz != 24000000 || !h || !r || ch >= 4)
        return -1;
    const dfs_prepare_io *i = s->base;
    struct ctx c = {s, 0xf7000000ull + ch * 0x1000000ull, 0xfe0c0000ull + ch * 0x10000ull};
    uint64_t t = i->read64(i->ctx, r + 0x230);
    if (!t || i->read(i->ctx, t) != 1848 || i->read(i->ctx, r + 0x1b0) != 1848 ||
        i->read(i->ctx, r + 0x1b4) != 8 || i->read(i->ctx, r + 108 * ch) != 1 ||
        i->read(i->ctx, h + 0xd8 + 4 * ch) != ch)
        return -1;
    if (i->read64(i->ctx, h + 32 * ch) != c.ctl || i->read64(i->ctx, h + 32 * ch + 8) != c.phy ||
        i->read64(i->ctx, h + (ch < 2 ? 0xc8 : 0xd0)) != 0xfd59c000ull + (ch / 2) * 0x1000ull)
        return -1;
    /* Physical CH0 readback is 0x2738; accept only the observed bit-13
  * variant in addition to 0x0738. Bit semantics not yet proven. */
    if ((rd(&c, COLD_CTL, 0x10008) & 3) || (rd(&c, COLD_PHY, 0xb8) & ~0x2000u) != 1848u)
        return -1;
    out->stage = 1;
    int rc = dfs_state_save(i, h, ch, r, s->polls);
    if (rc)
        return rc;
    struct cold_io io = {&c, rd, wr, delay};
    out->stage = 2;
    rc = vendor1848_group_scan(&io, s->polls, &out->group);
    if (rc)
        return rc;
    /* acb4: stack ff, w2=rank, w4=w5=w7=0, w6=0x10. One rank only.
  * Original ignores return; checked implementation stops on failure. */
    out->stage = 3;
    rc = training_high_dispatch_ex(&io, 1848, 0, 0, 0, 16, s->polls, 0, 0);
    if (rc)
        return rc;
    out->ranks_trained = 1;
    out->stage = 4;
    return 0;
}

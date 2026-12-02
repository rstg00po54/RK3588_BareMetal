#include "vendor1848_delay.h"
#if __has_include("internal.h")
#include "internal.h"
#else
#include "training_high_dispatch.h"
#endif
struct ctx {
    dfs_native *s;
    uint64_t ctl, phy;
};
static uint32_t rd(void *v, unsigned sp, uint32_t off) {
    struct ctx *c = v;
    return c->s->base->read(c->s->base->ctx, (sp ? c->phy : c->ctl) + off);
}
static void wr(void *v, unsigned sp, uint32_t off, uint32_t x) {
    struct ctx *c = v;
    c->s->base->write(c->s->base->ctx, (sp ? c->phy : c->ctl) + off, x);
}
static void delay(void *v, uint32_t us) {
    struct ctx *c = v;
    c->s->delay(c->s->base->ctx, us);
}
static void rm(struct ctx *c, uint32_t off, uint32_t mask, uint32_t bits) {
    wr(c, 1, off, (rd(c, 1, off) & mask) | bits);
}
static int pulse(struct ctx *c) {
    uint64_t a[6] = {c->phy}, ret;
    return dfs_native_call(c->s, 0x16c0, a, &ret);
}
int vendor1848_delay_scan(dfs_native *s, uint64_t h, uint64_t r, unsigned ch,
                          struct vendor1848_delay_result *out) {
    if (!out)
        return -1;
    *out = (struct vendor1848_delay_result){0};
    if (!s || !s->base || !s->base->read || !s->base->write || !s->base->read64 || !s->delay ||
        !s->polls || !s->header || s->ref_hz != 24000000 || !h || !r || ch >= 4)
        return -1;
    struct ctx c = {s, 0xf7000000ull + ch * 0x1000000ull, 0xfe0c0000ull + ch * 0x10000ull};
    const dfs_prepare_io *i = s->base;
    if (i->read64(i->ctx, h + 32 * ch) != c.ctl || i->read64(i->ctx, h + 32 * ch + 8) != c.phy ||
        i->read(i->ctx, r + 108 * ch) != 1 || i->read(i->ctx, r + 0x1b0) != 1848 ||
        i->read(i->ctx, r + 0x1b4) != 8)
        return -1;
    uint64_t t = i->read64(i->ctx, r + 0x230);
    if (!t || i->read(i->ctx, t) != 1848)
        return -1;
    struct cold_io io = {&c, rd, wr, delay};
    out->stage = 1;
    for (unsigned fine = 0; fine < 8; fine++)
        for (unsigned coarse = 0; coarse < 8; coarse++) {
            if (fine && coarse)
                continue;
            uint32_t v = 0x200u | (fine << 11) | (coarse << 15);
            for (unsigned j = 0; j < 16; j++)
                rm(&c, 0xb00 + 4 * j, 0xfffc47ffu, v);
            int rc = pulse(&c);
            if (rc)
                return rc;
            rc = training_high_dispatch_ex(&io, 1848, 0, 0, 0, 16, s->polls, 0, 0);
            if (rc)
                return rc;
            for (unsigned j = 0; j < 16; j++) {
                unsigned off = 12 * (j & 7), shift = 16 * (j / 8);
                uint32_t a = rd(&c, 1, 0x190 + off), b = rd(&c, 1, 0x614 + off);
                uint32_t score = (((a >> shift) & 1023u) - ((b >> shift) & 1023u)) * 2u;
                if (score > (out->lanes[j] >> 16))
                    out->lanes[j] = (score << 16) | (coarse << 8) | fine;
            }
            out->candidates++;
        }
    out->stage = 2;
    for (unsigned j = 0; j < 16; j++) {
        uint32_t v = out->lanes[j];
        if (!(v >> 16))
            out->zero_scores++;
        rm(&c, 0xb00 + 4 * j, 0xfffc47ffu, 0x200u | ((v & 255u) << 11) | (((v >> 8) & 255u) << 15));
    }
    int rc = pulse(&c);
    if (rc)
        return rc;
    out->stage = 3;
    rc = training_high_dispatch_ex(&io, 1848, 0, 0, 0, 24, s->polls, 0, 0);
    if (rc)
        return rc;
    out->stage = 4;
    uint64_t a[6] = {r, h, ch, 1, 0, 0}, ret;
    rc = dfs_native_call(s, 0x3af4, a, &ret);
    if (rc)
        return rc;
    out->stage = 5;
    return 0;
}

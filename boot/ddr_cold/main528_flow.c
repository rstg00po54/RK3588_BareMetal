#include "main528_flow.h"
#include "post528_50bc.h"
int cold_mrr_fragment(const struct cold_io *, unsigned, unsigned, unsigned, unsigned, uint8_t *);
static int enter(const struct main528_platform *p, struct main528_result *r, enum main528_stage s,
                 unsigned ch)
{
    r->stage = s;
    r->ch = ch;
    return p->gate(p->ctx, r);
}
#define TRY(expr)                                                                                  \
    do                                                                                             \
    {                                                                                              \
        int e = (expr);                                                                            \
        if (e)                                                                                     \
        {                                                                                          \
            r->rc = e;                                                                             \
            return e;                                                                              \
        }                                                                                          \
    } while (0)
#define ST(s, ch) TRY(enter(p, r, s, ch))
int main528_flow(const struct main528_platform *p, unsigned polls, struct main528_result *r)
{
    if (!r)
        return COLD_BAD_ARG;
    *r = (struct main528_result){.ch = 4, .rc = COLD_BAD_ARG};
    if (!p || !p->mmio.read || !p->mmio.write || !p->mmio.delay_us || !p->memory.read32 ||
        !p->memory.write32 || !p->gate || !p->publish || !p->tags || !p->param || !polls)
        return COLD_BAD_ARG;
    if (p->skip_late_training > 1 || p->retain_zero_scores > 1 ||
        (p->skip_late_training && p->retain_zero_scores))
        return COLD_BAD_ARG;
    const struct cold_io *i = &p->mmio;
    ST(MAIN528_CLEAR, 4);
    i->write(i->ctx, 0xfd586300UL, 0);
    i->write(i->ctx, 0xfd587240UL, 0);
    ST(MAIN528_PROBE, 4);
    TRY(cold_probe528(i, polls, &r->probe));
    ST(MAIN528_SECOND, 4);
    TRY(cold_second528(i, polls, &r->probe, &r->second));
    for (unsigned ch = 0; ch < 4; ch++)
    {
        ST(MAIN528_TRAIN, ch);
        TRY(cold_train528_ca_hold(i, ch, polls, &r->ca));
        TRY(cold_train528_mode8_held(i, ch, polls, &r->mode8));
        /* Observed continuous model's AFC/B4 path; physical provenance
         * and alternative pulse branch remain unresolved. */
        uintptr_t a = 0xfe0c0000UL + ch * 0x10000UL;
        i->write(i->ctx, a + 0xafc,
                 (i->read(i->ctx, a + 0xafc) & 0xfffff800U) | (i->read(i->ctx, a + 0xb4) >> 21));
        i->write(i->ctx, a + 0xb4, i->read(i->ctx, a + 0xb4) | 0x20000U);
        i->write(i->ctx, a + 0xb4, i->read(i->ctx, a + 0xb4) & ~0x20000U);
        r->trained_mask |= 1U << ch;
    }
    ST(MAIN528_POST50, 4);
    uint8_t mr5;
    TRY(cold_mrr_fragment(i, 0, 1, 5, polls, &mr5));
    if (mr5 != 1)
    {
        r->rc = -5;
        return -5;
    }
    struct lp4x_geo geo[4];
    for (unsigned ch = 0; ch < 4; ch++)
        geo[ch] = r->probe.channel[ch].geometry;
    TRY(post528_50bc_reference(i, geo, polls));
    ST(MAIN528_WALK, 4);
    TRY(post528_walk_reference(&p->memory, &r->walk));
    for (unsigned ch = 0; ch < 4; ch++)
    {
        ST(MAIN528_LATE, ch);
        if (p->skip_late_training)
        {
            r->bypassed_mask |= 1U << ch;
            continue;
        }
        TRY(p->retain_zero_scores ? post528_late_channel_retain(i, ch, polls, &r->late)
                                  : post528_late_channel(i, ch, polls, &r->late));
        r->late_mask |= 1U << ch;
    }
    /* For the explicit A/B path, the platform gate must independently
     * check fresh memory before accepting finalization. The bypass mask
     * records skipped channels; never report them as late-trained. */
    if (r->trained_mask != 15 || (r->late_mask | r->bypassed_mask) != 15 ||
        (r->late_mask & r->bypassed_mask))
        return COLD_BAD_ARG;
    ST(MAIN528_FINAL, 4);
    TRY(post528_finalize_reference(i, &r->probe, &r->second, r->late_mask | r->bypassed_mask,
                                   p->publish, p->ctx, p->tags, p->param, &r->final));
    r->stage = MAIN528_DONE;
    r->ch = 4;
    r->rc = 0;
    return 0;
}

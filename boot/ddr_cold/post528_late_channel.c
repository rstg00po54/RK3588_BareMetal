#include "post528_late.h"
#include "post528_scan_boundary.h"
#include "post528_scan_sweep.h"
/* Union of fields changed by both sweep implementations. The group
 * sweep uses keep=0x47ff and ORs bit9, hence includes high fields. */
static uint32_t tap_mask(unsigned j)
{
    return j < 18 ? 0x0003ba00U : 0xffffba00U;
}
static int restore_taps(const struct cold_io *i, uintptr_t p, const uint32_t saved[20],
                        struct post528_late_result *r)
{
    for (unsigned j = 0; j < 20; j++)
    {
        uintptr_t a = p + 0xb00 + 4 * j;
        uint32_t m = tap_mask(j);
        i->write(i->ctx, a, (i->read(i->ctx, a) & ~m) | (saved[j] & m));
    }
    uintptr_t a = p + 0x50;
    uint32_t v = i->read(i->ctx, a);
    if (v & 0x01000000U)
        return -10;
    i->write(i->ctx, a, v | 0x01000000U);
    i->delay_us(i->ctx, 1);
    i->write(i->ctx, a, i->read(i->ctx, a) & ~0x01000000U);
    for (unsigned j = 0; j < 20; j++)
        if ((i->read(i->ctx, p + 0xb00 + 4 * j) ^ saved[j]) & tap_mask(j))
            return -10;
    r->restored_taps = 20;
    return COLD_OK;
}
/* Original ccb4 -> first sweep -> acdc -> second sweep -> b6d8 -> cd78.
 * Default path remains unchanged; optional retention is a diagnostic
 * hypothesis, not a reconstruction of an additional vendor branch. */
static int late_impl(const struct cold_io *i, unsigned ch, unsigned polls,
                     struct post528_late_result *r, unsigned retain)
{
    if (!i || !i->read || !i->write || !i->delay_us || ch >= 4 || !polls || !r)
        return COLD_BAD_ARG;
    struct post528_scan_saved s = {0};
    uint32_t saved[20];
    int rc;
    r->zero_scores = 0;
    r->restored_taps = 0;
    r->stage = 1;
    rc = post528_scan_pause(i, ch, polls, &s);
    if (rc)
        return rc;
    uintptr_t p = 0xfe0c0000UL + ch * 0x10000UL;
    if (retain)
        for (unsigned j = 0; j < 20; j++)
            saved[j] = i->read(i->ctx, p + 0xb00 + 4 * j);
    r->stage = 2;
    rc = post528_scan_sweep_first(i, ch, r->groups);
    if (rc)
        return rc;
    r->stage = 3;
    rc = post528_scan_shell(i, ch);
    if (rc)
        return rc;
    r->stage = 4;
    rc = post528_scan_sweep_second(i, ch, r->lanes);
    if (rc)
        return rc;
    for (unsigned j = 0; j < 2; j++)
        r->zero_scores += !(r->groups[j] >> 16);
    for (unsigned j = 0; j < 16; j++)
        r->zero_scores += !(r->lanes[j] >> 16);
    if (retain && r->zero_scores)
    {
        if (r->zero_scores != 18)
            return -11;
        rc = restore_taps(i, p, saved, r);
        if (rc)
            return rc;
    }
    r->stage = 5;
    rc = cold_train528_mode8(i, ch, polls, &r->mode8);
    if (rc)
        return rc;
    r->stage = 6;
    rc = post528_scan_resume(i, ch, &s);
    if (rc)
        return rc;
    r->stage = 7;
    return COLD_OK;
}
int post528_late_channel(const struct cold_io *i, unsigned ch, unsigned polls,
                         struct post528_late_result *r)
{
    return late_impl(i, ch, polls, r, 0);
}
int post528_late_channel_retain(const struct cold_io *i, unsigned ch, unsigned polls,
                                struct post528_late_result *r)
{
    return late_impl(i, ch, polls, r, 1);
}

/* Each channel gets one independent subset, using the same pause/resume
 * boundary. No memory accesses until resume succeeds. */
int post528_late_subset(const struct cold_io *i, unsigned ch, unsigned polls, unsigned kind,
                        struct post528_late_result *r)
{
    if (!i || !i->read || !i->write || !i->delay_us || ch >= 4 || kind >= 4 || !polls || !r)
        return COLD_BAD_ARG;
    *r = (struct post528_late_result){0};
    struct post528_scan_saved s = {0};
    int rc;
    r->stage = 1;
    rc = post528_scan_pause(i, ch, polls, &s);
    if (rc)
        return rc;
    if (kind == 1 || kind == 2)
    {
        r->stage = 2;
        rc = post528_scan_sweep_first(i, ch, r->groups);
        if (rc)
            return rc;
        if (kind == 2)
        {
            r->stage = 3;
            rc = post528_scan_shell(i, ch);
            if (rc)
                return rc;
            r->stage = 4;
            rc = post528_scan_sweep_second(i, ch, r->lanes);
            if (rc)
                return rc;
        }
    }
    else if (kind == 3)
    {
        r->stage = 5;
        rc = cold_train528_mode8(i, ch, polls, &r->mode8);
        if (rc)
            return rc;
    }
    r->stage = 6;
    rc = post528_scan_resume(i, ch, &s);
    if (rc)
        return rc;
    r->stage = 7;
    return COLD_OK;
}

int post528_late_split(const struct cold_io *i, unsigned ch, unsigned polls,
                       struct post528_late_result *r)
{
    return post528_late_subset(i, ch, polls, ch, r);
}

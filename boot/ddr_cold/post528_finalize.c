#include "post528_finalize.h"
int post528_late(const struct cold_io *, unsigned);
/* Fixed board ordering from b8fc..b94c. No live backend. The existing
 * guarded CE24 helper requires real hiword-mask readback semantics. */
int post528_finalize_reference(const struct cold_io *i, const struct probe528_result *p,
                               const struct first528_result *s, unsigned late_mask,
                               post528_publish_bytes publish, void *ctx,
                               const uint8_t tags[POST528_ATAG_SIZE],
                               const uint8_t param[POST528_PARAM_SIZE],
                               struct post528_finalize_result *r)
{
    if (!i || !i->read || !i->write || !p || !s || late_mask != 15 || !publish || !tags || !param ||
        !r)
        return COLD_BAD_ARG;
    r->stage = 1;
    int rc = map528_publish(i, p, s, late_mask, &r->map);
    if (rc)
        return rc;
    r->stage = 2;
    for (unsigned ch = 0; ch < 4; ch++)
        i->write(i->ctx, 0xfd800024UL + ch * 0x4000UL, 0x20002000U);
    r->stage = 3;
    rc = publish(ctx, 0x001fe000UL, tags, POST528_ATAG_SIZE);
    if (rc)
        return rc;
    r->stage = 4;
    rc = post528_late(i, late_mask);
    if (rc)
        return rc;
    r->stage = 5;
    rc = publish(ctx, 0x00104000UL, param, POST528_PARAM_SIZE);
    if (rc)
        return rc;
    r->stage = 6;
    return COLD_OK;
}

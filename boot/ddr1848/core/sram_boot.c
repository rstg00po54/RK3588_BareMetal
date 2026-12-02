#include "sram_boot.h"
#include "params.h"
static const uint8_t header_data[] = {
#include "sram_header.inc"
};
_Static_assert(sizeof(header_data) == 0x194, "table length");
_Static_assert(SRAM_H_OFF >= 0x3438 && SRAM_H_OFF + 0x108 <= SRAM_R_OFF, "H overlap");
_Static_assert(SRAM_R_OFF + 0x358 <= SRAM_P_OFF && SRAM_P_OFF + 148 <= SRAM_T_OFF &&
                   SRAM_T_OFF + 684 <= SRAM_WORK_SIZE,
               "workspace overlap");
#define W(a, v) s->base->write(s->base->ctx, (a), (v))
#define R(a) s->base->read(s->base->ctx, (a))
#define Q(a) s->base->read64(s->base->ctx, (a))
static void qwrite(dfs_native *s, uint64_t a, uint64_t v)
{
    W(a, (uint32_t)v);
    W(a + 4, (uint32_t)(v >> 32));
}
int sram_workspace_prepare(dfs_native *s, uint64_t w, unsigned size)
{
    if (!s || !s->base || !s->base->read || !s->base->read64 || !s->base->write || !w || (w & 15) ||
        size < SRAM_WORK_SIZE || w > UINT64_MAX - SRAM_WORK_SIZE)
        return -1;
    for (unsigned i = 0; i < SRAM_WORK_SIZE; i += 4)
        W(w + i, 0);
    for (unsigned i = 0; i < sizeof(header_data); i += 4)
    {
        uint32_t v = 0;
        for (unsigned j = 0; j < 4; j++)
            v |= (uint32_t)header_data[i + j] << (j * 8);
        W(w + i, v);
    }
    s->header = w;
    uint64_t h = w + SRAM_H_OFF, r = w + SRAM_R_OFF, p = w + SRAM_P_OFF, t = w + SRAM_T_OFF;
    /* Old pointer table location is header-relative; replace vendor absolute pointers. */
    qwrite(s, w + 0x1040, h);
    qwrite(s, w + 0x1048, r);
    qwrite(s, w + 0x0ff8, p);
    qwrite(s, w + 0x1018, t);
    if (main_platform_descriptor(s, h))
        return -1;
    for (unsigned i = 0; i < 4; i++)
        W(h + 0xd8 + 4 * i, i);
    /* Other flags intentionally zero: experimental narrow model, not full vendor setup. */
    return 0;
}
int sram_workspace_preflight(dfs_native *s, uint64_t w, unsigned type)
{
    if (!s || !s->base || !s->base->read || !s->base->read64 || !s->base->write || s->header != w ||
        (type != 7 && type != 8) || !w || w > UINT64_MAX - SRAM_WORK_SIZE)
        return -1;
    uint64_t h = w + SRAM_H_OFF, r = w + SRAM_R_OFF, p = w + SRAM_P_OFF, t = w + SRAM_T_OFF;
    if (R(w) != 0x12345678 || Q(w + 0x1040) != h || Q(w + 0x1048) != r || Q(w + 0xff8) != p ||
        Q(w + 0x1018) != t || R(w + 0x3434) != 0)
        return -1;
    for (unsigned i = 0; i < 4; i++)
        if (R(h + 0xd8 + 4 * i) != i || Q(h + 32 * i) != 0xf7000000ull + 0x1000000ull * i ||
            Q(h + 32 * i + 8) != 0xfe0c0000ull + 0x10000ull * i)
            return -1;
#ifdef SRAM_SLOT_SELFTEST
    /* Same 6dc4 LP4 adapter without retaining the general MMIO dispatcher. */
    uint32_t rr[214], pp[37], tt[171];
    for (unsigned i = 0; i < 214; i++)
        rr[i] = R(r + 4 * i);
    int rc = params_lp4(rr, pp, tt, 528, type, 0);
    if (!rc)
    {
        rr[0x228 / 4] = (uint32_t)p;
        rr[0x22c / 4] = (uint32_t)(p >> 32);
        rr[0x230 / 4] = (uint32_t)t;
        rr[0x234 / 4] = (uint32_t)(t >> 32);
        for (unsigned i = 0; i < 214; i++)
            W(r + 4 * i, rr[i]);
        for (unsigned i = 0; i < 37; i++)
            W(p + 4 * i, pp[i]);
        for (unsigned i = 0; i < 171; i++)
            W(t + 4 * i, tt[i]);
    }
#else
    uint64_t a[6] = {r, p, t, 528, type, 0}, out;
    int rc = dfs_native_call(s, 0x6dc4, a, &out);
#endif
    if (rc)
        return rc;
    if (Q(r + 0x228) != p || Q(r + 0x230) != t || R(r + 0x1b0) != 528 || R(r + 0x1b4) != type)
        return -2;
    return 0;
}
__attribute__((section(".text.sram_model_cold"))) int
sram_model_cold(dfs_native *s, uint64_t w, unsigned size, unsigned type, main_mapped_result *res)
{
    if (!res || (type != 7 && type != 8))
        return -1;
    *res = (main_mapped_result){0};
    int rc = sram_workspace_prepare(s, w, size);
    if (rc)
        return rc;
    if ((rc = sram_workspace_preflight(s, w, type)))
        return rc;
    if ((rc = main_platform_handshake(s, w + SRAM_H_OFF)))
        return rc;
    return main_cold_mapped_native(s, w + SRAM_H_OFF, w + SRAM_R_OFF, w + SRAM_P_OFF,
                                   w + SRAM_T_OFF, type, res);
}

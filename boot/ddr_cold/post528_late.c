/* v1.18 ce24..cecc, cf38 descriptor bases; isolated post-map experiment.
 * Only the measured fixed-528 cold state. No firewall or DRAM writes. */
#include "cold_steps.h"
#include "post528_operating_mode.h"
#define CRU 0xfd7c0000UL
static uintptr_t phy(unsigned ch)
{
    return 0xfe0c0018UL + ch * 0x10000UL;
}
static uintptr_t grf(unsigned ch)
{
    return (ch < 2 ? 0xfd59c000UL : 0xfd59d000UL) + 0x30 * (ch & 1) + 0x1c;
}
static const uint32_t pre[] = {0, 0, 0x200, 0, 0, 0x200};
static const uint32_t post[] = {0xaa05, 0xa0, 0x263, 0xaa05, 0xa0, 0x263};
static const struct
{
    uint16_t off;
    uint32_t word;
} seq[] = {{0x850, 0x22012201}, {0x854, 0x00200020}, {0x85c, 0x22012201}, {0x860, 0x00200020},
           {0x850, 0x88048804}, {0x854, 0x00800080}, {0x85c, 0x88048804}, {0x860, 0x00800080},
           {0x858, 0x00630063}, {0x864, 0x00630063}};
int post528_late(const struct cold_io *i, unsigned mask)
{
    if (!i || !i->read || !i->write || mask != 15)
        return COLD_BAD_ARG;
    for (unsigned j = 0; j < 6; j++)
        if (i->read(i->ctx, CRU + 0x850 + 4 * j) != pre[j])
            return COLD_BAD_ARG;
    uint32_t p[4];
    for (unsigned ch = 0; ch < 4; ch++)
    {
        uintptr_t b = 0xf7000000UL + ch * 0x1000000UL;
        if (i->read(i->ctx, b + 0x10000) != 0x01080002 || i->read(i->ctx, b + 0x10008) != 0 ||
            !post528_operating_mode(i, b, i->read(i->ctx, b + 0x10014)) ||
            (i->read(i->ctx, b + 0x10514) & 1) != 1 || i->read(i->ctx, b + 0x20090) != 1 ||
            i->read(i->ctx, grf(ch)) != 0x10)
            return COLD_BAD_ARG;
        p[ch] = i->read(i->ctx, phy(ch));
        if (p[ch] != 0x000c4440)
            return COLD_BAD_ARG;
    }
    /* Preserve vendor ordering; do not substitute full readback values. */
    for (unsigned j = 0; j < sizeof(seq) / sizeof(seq[0]); j++)
        i->write(i->ctx, CRU + seq[j].off, seq[j].word);
    for (unsigned j = 0; j < 6; j++)
        if (i->read(i->ctx, CRU + 0x850 + 4 * j) != post[j])
            return -8;
    for (unsigned ch = 0; ch < 4; ch++)
    {
        /* Vendor reads PHY after the CRU writes; reject a changed pre-state. */
        uint32_t current = i->read(i->ctx, phy(ch));
        if (current != p[ch])
            return -8;
        i->write(i->ctx, phy(ch), current | 0x1000);
        i->write(i->ctx, grf(ch), 0x000f000f);
        if (i->read(i->ctx, phy(ch)) != (p[ch] | 0x1000) || i->read(i->ctx, grf(ch)) != 0x1f)
            return -8;
    }
    return 0;
}

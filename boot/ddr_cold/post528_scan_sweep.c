#include "post528_scan_sweep.h"
#include "post528_scan_boundary.h"
#include "post528_scan_score.h"
static int valid(const struct cold_io *i, unsigned ch)
{
    return i && i->read && i->write && i->delay_us && ch < 4;
}
static uint32_t rd(const struct cold_io *i, uintptr_t a)
{
    return i->read(i->ctx, a);
}
static void wr(const struct cold_io *i, uintptr_t a, uint32_t v)
{
    i->write(i->ctx, a, v);
}
static void rmw(const struct cold_io *i, uintptr_t a, uint32_t keep, uint32_t set)
{
    wr(i, a, (rd(i, a) & keep) | set);
}
static void pulse(const struct cold_io *i, uintptr_t p)
{
    rmw(i, p + 0x50, ~0U, 0x01000000);
    i->delay_us(i->ctx, 1);
    rmw(i, p + 0x50, 0xfeffffffU, 0);
}
/* a3c8..a45c and aca0..acb0: two group sums, 16-bit wrap. */
int post528_scan_first_score(const uint32_t a[8], const uint32_t b[8], unsigned fine,
                             unsigned coarse, uint32_t r[2])
{
    if (!a || !b || !r || fine > 7 || coarse > 7)
        return COLD_BAD_ARG;
    for (unsigned g = 0; g < 2; g++)
    {
        uint16_t score = 0;
        for (unsigned j = 0; j < 8; j++)
            score = (uint16_t)(score + ((a[j] >> (16 * g)) & 1023U) - ((b[j] >> (16 * g)) & 1023U));
        if (score > (r[g] >> 16))
            r[g] = ((uint32_t)score << 16) | (coarse << 8) | fine;
    }
    return COLD_OK;
}
/* Preserve original packed-word read ordering; the same address is read
 * again for its high half, rather than assuming a stable sample. */
static void samples(const struct cold_io *i, uintptr_t p, uint32_t a[8], uint32_t b[8])
{
    for (unsigned j = 0; j < 16; j++)
    {
        unsigned k = j & 7, shift = (j / 8) * 16;
        uint32_t m = 1023U << shift;
        uint32_t x = rd(i, p + 0x190 + 12 * k), y = rd(i, p + 0x614 + 12 * k);
        if (j < 8)
        {
            a[k] = x & m;
            b[k] = y & m;
        }
        else
        {
            a[k] |= x & m;
            b[k] |= y & m;
        }
    }
}
static uint32_t encode(uint32_t r)
{
    return ((r & 0xffU) << 11) | (((r >> 8) & 0xffU) << 15);
}
int post528_scan_sweep_first(const struct cold_io *i, unsigned ch, uint32_t r[2])
{
    if (!valid(i, ch) || !r)
        return COLD_BAD_ARG;
    uintptr_t p = 0xfe0c0000UL + ch * 0x10000UL;
    uint32_t a[8], b[8];
    r[0] = r[1] = 0;
    for (unsigned j = 0; j < 18; j++)
        rmw(i, p + 0xb00 + 4 * j, 0xfffc45ffU, 0x200);
    for (unsigned fine = 0; fine < 8; fine++)
        for (unsigned coarse = 0; coarse < 8; coarse++)
        {
            if (fine && coarse)
                continue;
            uint32_t v = 0x200U | (fine << 11) | (coarse << 15);
            rmw(i, p + 0xb48, 0x47ffU, v);
            rmw(i, p + 0xb4c, 0x47ffU, v);
            pulse(i, p);
            int rc = post528_scan_shell(i, ch);
            if (rc)
                return rc;
            samples(i, p, a, b);
            rc = post528_scan_first_score(a, b, fine, coarse, r);
            if (rc)
                return rc;
        }
    for (unsigned j = 0; j < 2; j++)
        rmw(i, p + 0xb48 + 4 * j, 0xfffc47ffU, 0x200U | encode(r[j]));
    pulse(i, p);
    return COLD_OK;
}
int post528_scan_sweep_second(const struct cold_io *i, unsigned ch, uint32_t r[16])
{
    if (!valid(i, ch) || !r)
        return COLD_BAD_ARG;
    uintptr_t p = 0xfe0c0000UL + ch * 0x10000UL;
    uint32_t a[8], b[8];
    for (unsigned j = 0; j < 16; j++)
        r[j] = 0;
    for (unsigned fine = 0; fine < 8; fine++)
        for (unsigned coarse = 0; coarse < 8; coarse++)
        {
            if (fine && coarse)
                continue;
            uint32_t v = (fine << 11) | (coarse << 15);
            for (unsigned j = 0; j < 16; j++)
                rmw(i, p + 0xb00 + 4 * j, 0xfffc47ffU, v);
            pulse(i, p);
            int rc = post528_scan_shell(i, ch);
            if (rc)
                return rc;
            samples(i, p, a, b);
            rc = post528_scan_score(a, b, fine, coarse, r);
            if (rc)
                return rc;
        }
    for (unsigned j = 0; j < 16; j++)
        rmw(i, p + 0xb00 + 4 * j, 0xfffc47ffU, encode(r[j]));
    pulse(i, p);
    return COLD_OK;
}

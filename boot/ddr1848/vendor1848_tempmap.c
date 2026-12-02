#include "vendor1848_tempmap.h"
static uint32_t sh(uint32_t x, unsigned n)
{
    return x << (n & 31u);
}
/* ASRV of positive constant 2 is simply a masked unsigned right shift. */
int vendor1848_pack1174(const uint32_t g[27], const uint32_t c[3], unsigned ch, uint32_t pair[2])
{
    if (!g || !c || !pair || ch > 3)
        return -1;
    unsigned k = ch & 1u, n = 16 * k, m = 2 * k;
    uint32_t a = pair[0] & 0xffff1fffu, b = pair[1] & 0xffffcfffU;
    a |= (c[1] & 7u) << 13;
    b |= ((c[1] >> 3) & 3u) << 12;
    a |= ((c[2] > 2 ? 2 : c[2]) - 1u) << 12;
    a |= sh(g[5], k + 30) | sh(1, k + 28);
    if (!k)
    {
        a = (a & ~0x800u) | ((g[0] == 2) ? 0x800u : 0);
        b = (b & ~0x4000u) | ((g[0] == 4) ? 0x4000u : 0);
    }
    else
        a |= sh(g[0] - 1, 27);
    a |= sh(g[1] - 9, n + 9);
    a |= sh(g[2] != 3, n + 8);
    a |= sh(2u >> (g[3] & 31u), n + 2);
    a |= sh(2u >> (g[4] & 31u), n);
    a = (a & ~sh(3, n + 6)) | sh((g[6] - 13) & 3, n + 6);
    b = (b & ~sh(1, m + 5)) | sh(((g[6] - 13) >> 2) & 1, m + 5);
    if (g[7])
    {
        a = (a & ~sh(3, n + 4)) | sh((g[7] - 13) & 3, n + 4);
        b = (b & ~sh(1, m + 4)) | sh(((g[7] - 13) >> 2) & 1, m + 4);
    }
    if (!k && g[0] > 2)
    {
        if (g[8] != g[6])
            b |= 0x8000;
        if (g[9] != g[6])
            b |= 0x10000;
    }
    b |= 0x30000000u | sh(g[1] - 9, m);
    pair[0] = a;
    pair[1] = b;
    return 0;
}
int vendor1848_tempmap_plan(const uint32_t g[4][27], const uint32_t c[3], const uint32_t mr8[4],
                            struct vendor1848_tempmap_plan *out)
{
    if (!out)
        return -1;
    *out = (struct vendor1848_tempmap_plan){0};
    if (!g || !c || !mr8 || c[0] != 1848 || c[1] != 8 || c[2] != 4)
        return -1;
    for (unsigned ch = 0; ch < 4; ch++)
    {
        const uint32_t *q = g[ch];
        if (q[0] != 1 || q[1] != 10 || q[2] != 3 || q[3] != 1 || q[4] != 1 || q[5] || q[6] != 16 ||
            q[7] || q[8] || q[9] || mr8[ch] > 255)
            return -1;
    }
    struct vendor1848_tempmap_plan p = {0};
    p.type_rank = c[1] << 27;
    for (unsigned ch = 0; ch < 4; ch++)
    {
        p.type_rank |= g[ch][4] << (12 + ch);
        p.mr8 |= mr8[ch] << (8 * ch);
        if (ch & 1u)
        {
            p.words[ch][0] = p.words[ch - 1][0];
            p.words[ch][1] = p.words[ch - 1][1];
        }
        if (vendor1848_pack1174(g[ch], c, ch, p.words[ch]))
            return -1;
        p.sched[ch] = g[ch][14];
        p.size[ch] = 0x40; /* original forces 4GiB aperture for non-8GiB single rank */
    }
    *out = p;
    return 0;
}

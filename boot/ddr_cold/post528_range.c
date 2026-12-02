#include "post528_range.h"
static const struct
{
    uint32_t base, words;
} areas[] = {
    {0x02000000U, 0x100000U / 4}, {0x04000000U, 1024}, {0x08000000U, 1024}, {0x10000000U, 1024}};
#define N (sizeof areas / sizeof areas[0])
int range528_allowed(uint64_t a)
{
    if (a & 3)
        return 0;
    for (unsigned k = 0; k < N; k++)
        if (a >= areas[k].base && a < (uint64_t)areas[k].base + 4 * areas[k].words)
            return 1;
    return 0;
}
static uint32_t pattern(uint32_t a, unsigned round)
{
    uint32_t x = a ^ 0xa5c39e71U;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return round == 0 ? x : round == 1 ? ~x : ((a & 4) ? 0x55555555U : 0xaaaaaaaaU);
}
int range528_pass(const struct phase528_io *i, unsigned round, struct range528_result *r)
{
    if (!i || !i->read || !i->write || !r || round > 2)
        return -1;
    *r = (struct range528_result){0};
    r->phase = 1;
    /* Probe both ends of all areas before the first write. */
    for (unsigned k = 0; k < N; k++)
        for (unsigned j = 0; j < 2; j++)
        {
            r->address = areas[k].base + (j ? 4 * (areas[k].words - 1) : 0);
            if (i->read(i->ctx, r->address, &r->actual))
                return -2;
            r->reads++;
        }
    r->phase = 2;
    for (unsigned k = 0; k < N; k++)
        for (unsigned j = 0; j < areas[k].words; j++)
        {
            r->address = areas[k].base + 4 * j;
            r->expected = pattern((uint32_t)r->address, round);
            if (i->write(i->ctx, r->address, r->expected))
                return -3;
            r->writes++;
        }
    r->phase = 3;
    /* Write every region before verifying any, to detect sampled aliases. */
    for (unsigned k = 0; k < N; k++)
        for (unsigned j = 0; j < areas[k].words; j++)
        {
            unsigned w = round == 1 ? areas[k].words - 1 - j : j;
            r->address = areas[k].base + 4 * w;
            r->expected = pattern((uint32_t)r->address, round);
            if (i->read(i->ctx, r->address, &r->actual))
                return -4;
            r->reads++;
            if (r->actual != r->expected)
                return -5;
        }
    r->phase = 4;
    return 0;
}

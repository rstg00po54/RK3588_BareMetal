#include "post528_scheduler.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct mock
{
    unsigned n, ch;
    uint32_t w[6];
};
static uint32_t rd(void *ctx, uintptr_t a)
{
    struct mock *m = ctx;
    assert(a == 0xf7010000UL + m->ch * 0x1000000UL);
    return 0x01080002;
}
static void wr(void *ctx, uintptr_t a, uint32_t v)
{
    struct mock *m = ctx;
    static const unsigned o[] = {0x10, 0x14, 0x18, 0x20, 0x24, 0x1c};
    assert(m->n < 6 && a == 0xfe000000UL + m->ch * 0x2000UL + o[m->n]);
    m->w[m->n++] = v;
}
int main(void)
{
    static const struct post528_sch_input input[] = {
        {10, 10, 10, 8, 33, 6, 8, 8, 22, 2, 0, 1, 10, 6, 16, 0, 5},
        {14, 11, 13, 10, 42, 9, 11, 12, 31, 18, 2, 3, 14, 8, 20, 0, 5}};
    static const uint32_t expected[8][6] = {
        {1326582288, 184747784, 3076, 4369, 44, 828},
        {1410796565, 251922957, 3076, 4369, 44, 1109},
        {1339214480, 2340636456, 1008192708, 1681854737, 4174622380U, 3500901180U},
        {1423428757, 2407811629, 1008192708, 1681854737, 4174622380U, 3500901461U},
        {1326582288, 184747786, 3076, 4369, 44, 828},
        {1410796565, 251922958, 3076, 4369, 44, 1109},
        {1339214480, 2340636458, 1008192708, 1681854737, 4174622380U, 3500901180U},
        {1423428757, 2407811630, 1008192708, 1681854737, 4174622380U, 3500901461U}};
    unsigned k = 0;
    for (unsigned flag = 0; flag < 2; flag++)
        for (unsigned seed = 0; seed < 2; seed++)
            for (unsigned variant = 0; variant < 2; variant++, k++)
                for (unsigned ch = 0; ch < 4; ch++)
                {
                    struct post528_sch_input t = input[variant];
                    t.param40 = flag;
                    uint8_t r[24];
                    for (unsigned j = 0; j < 24; j++)
                        r[j] = seed ? (uint8_t)(j * 37 + 0xa5) : 0;
                    struct mock m = {.ch = ch};
                    struct cold_io i = {&m, rd, wr, 0};
                    assert(!post528_sch_reference(&i, ch, &t, r));
                    assert(m.n == 6 && !memcmp(m.w, expected[k], sizeof m.w));
                }
    puts("c6ec type8: 8 original vectors x 4 channel address mappings PASS");
}

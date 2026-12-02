#include "post528_recovered.h"
#include <assert.h>
#include <stdio.h>
struct reg
{
    uintptr_t a;
    uint32_t v;
};
struct mock
{
    struct reg r[32], w[16];
    unsigned n, nw, fail;
};
static uint32_t rd(void *ctx, uintptr_t a)
{
    struct mock *m = ctx;
    if (a == 0xf7010c84)
        return !m->fail;
    for (unsigned j = 0; j < m->n; j++)
        if (m->r[j].a == a)
            return m->r[j].v;
    return 0;
}
static void set(struct mock *m, uintptr_t a, uint32_t v)
{
    for (unsigned j = 0; j < m->n; j++)
        if (m->r[j].a == a)
        {
            m->r[j].v = v;
            return;
        }
    assert(m->n < 32);
    m->r[m->n++] = (struct reg){a, v};
}
static void wr(void *ctx, uintptr_t a, uint32_t v)
{
    struct mock *m = ctx;
    assert(m->nw < 16);
    m->w[m->nw++] = (struct reg){a, v};
    set(m, a, v);
}
static void delay(void *ctx, unsigned us)
{
    (void)ctx;
    (void)us;
}
static void check(struct mock *m, unsigned j, uintptr_t a, uint32_t v)
{
    assert(j < m->nw && m->w[j].a == a && m->w[j].v == v);
}
int main(void)
{
    struct mock m;
    struct cold_io i = {&m, rd, wr, delay};
    /* Values captured by executing original 2748 machine instructions. */
    static const uint32_t expect[20][3] = {
        {0xa5a5f045, 0x12345649, 0x5a201234}, {0xa5a5f068, 0x1234566e, 0x5a301234},
        {0xa5a5f020, 0x12345649, 0x5a201234}, {0xa5a5f030, 0x1234566e, 0x5a301234},
        {0xa5a5f060, 0x12345663, 0x5a301234}, {0xa5a5f090, 0x12345696, 0x5a481234},
        {0xa5a5f030, 0x12345663, 0x5a301234}, {0xa5a5f048, 0x12345696, 0x5a481234},
        {0xa5a5f094, 0x12345698, 0x5a301234}, {0xa5a5f0e0, 0x123456e6, 0x5a481234},
        {0xa5a5f04a, 0x12345698, 0x5a301234}, {0xa5a5f070, 0x123456e6, 0x5a481234},
        {0xa5a5f0c9, 0x123456cd, 0x5a301234}, {0xa5a5f130, 0x12345736, 0x5a481234},
        {0xa5a5f065, 0x123456cd, 0x5a301234}, {0xa5a5f098, 0x12345736, 0x5a481234},
        {0xa5a5f0c9, 0x123456cd, 0x5a301234}, {0xa5a5f130, 0x12345736, 0x5a481234},
        {0xa5a5f065, 0x123456cd, 0x5a301234}, {0xa5a5f098, 0x12345736, 0x5a481234}};
    unsigned k = 0;
    for (unsigned row = 14; row <= 18; row++)
        for (unsigned flag = 0; flag < 2; flag++)
            for (unsigned f = 0; f < 2; f++)
            {
                m = (struct mock){0};
                set(&m, 0xf7010200, flag ? 0x136 : 0x36);
                set(&m, 0xf7000604, 0xa5a5f123);
                set(&m, 0xf7000038, 0x123456ab);
                set(&m, 0xf7000608, 0x5aab1234);
                assert(!post528_refresh_reference(&i, 0, row, f ? 800 : 528, 4) && m.nw == 5);
                check(&m, 0, 0xf7010c80, 0);
                check(&m, 1, 0xf7000604, expect[k][0]);
                check(&m, 2, 0xf7000038, expect[k][1]);
                check(&m, 3, 0xf7000608, expect[k][2]);
                check(&m, 4, 0xf7010c80, 1);
                k++;
            }
    /* Exact cb78 output for 8 flag combinations and one rank. */
    for (unsigned e8 = 0; e8 < 2; e8++)
        for (unsigned ec = 0; ec < 2; ec++)
            for (unsigned en = 0; en < 2; en++)
            {
                m = (struct mock){0};
                set(&m, 0xf7000008, 0x060a1817);
                set(&m, 0xf7000580, 0x07110204);
                set(&m, 0xf7010100, en);
                set(&m, 0xf7010180, 0xa5a500f0);
                set(&m, 0xfe0c0e04, 0x12345678);
                assert(!post528_cb78_reference(&i, 0, e8, ec ? 13 : 0));
                check(&m, 0, 0xfd59c018, 0xffff0004);
                check(&m, 1, 0xfd59c004, 0x001f0017);
                check(&m, 2, 0xfd59c024, en ? 0x2fff2fff : 0x2fff2000);
                check(&m, 3, 0xfd59c130, 0x40004000);
                check(&m, 4, 0xfe0c0e04, 0x92345678);
                unsigned j = 5;
                if (e8 || ec)
                    check(&m, j++, 0xf7010180, 0xa5a502f0);
                check(&m, j++, 0xf7010180, (e8 || ec ? 0xa5a50200 : 0xa5a50000) | (ec ? 0x10 : 0));
                check(&m, j++, 0xf7010180,
                      (e8 || ec ? 0xa5a50200 : 0xa5a50000) | (ec ? 0x10 : 0) | e8);
                assert(m.nw == j);
            }
    m = (struct mock){.fail = 1};
    assert(post528_refresh_reference(&i, 0, 16, 528, 4) == COLD_TIMEOUT && m.nw == 5);
    m = (struct mock){0};
    assert(post528_refresh_reference(&i, 0, 13, 528, 4) == COLD_BAD_ARG && !m.nw);
    assert(post528_cb78_reference(&i, 4, 0, 0) == COLD_BAD_ARG && !m.nw);
    puts("2748: 20 exact original vectors; cb78: 8 exact original flag vectors; timeout and guards "
         "PASS");
}

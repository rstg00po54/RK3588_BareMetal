#include "post528_range.h"
#include <assert.h>
#include <stdio.h>
static uint32_t ram[265216];
struct mock
{
    unsigned alias, corrupt, fail, ops;
};
static unsigned index_of(struct mock *m, uint64_t a)
{
    assert(range528_allowed(a));
    if (a < 0x02100000)
        return (a - 0x02000000) / 4;
    if (a < 0x04001000)
        return m->alias ? (a - 0x04000000) / 4 : 262144 + (a - 0x04000000) / 4;
    if (a < 0x08001000)
        return 263168 + (a - 0x08000000) / 4;
    return 264192 + (a - 0x10000000) / 4;
}
static int rd(void *c, uint64_t a, uint32_t *v)
{
    struct mock *m = c;
    if (++m->ops == m->fail)
        return -1;
    *v = ram[index_of(m, a)];
    if (m->corrupt && m->ops > 265224)
        *v ^= 1;
    return 0;
}
static int wr(void *c, uint64_t a, uint32_t v)
{
    struct mock *m = c;
    if (++m->ops == m->fail)
        return -1;
    ram[index_of(m, a)] = v;
    return 0;
}
int main(void)
{
    struct mock m = {0};
    struct phase528_io i = {&m, rd, wr};
    struct range528_result r;
    assert(!range528_allowed(0x02100000) && !range528_allowed(0x02000001) &&
           !range528_allowed(0xf7010000) && !range528_allowed(0x100001000ULL));
    for (unsigned k = 0; k < 3; k++)
    {
        m = (struct mock){0};
        assert(!range528_pass(&i, k, &r) && r.phase == 4 && r.writes == 265216 &&
               r.reads == 265224);
    }
    m = (struct mock){.alias = 1};
    assert(range528_pass(&i, 0, &r) == -5 && r.address == 0x02000000);
    m = (struct mock){.corrupt = 1};
    assert(range528_pass(&i, 0, &r) == -5);
    m = (struct mock){.fail = 1};
    assert(range528_pass(&i, 0, &r) == -2 && !r.writes);
    m = (struct mock){.fail = 9};
    assert(range528_pass(&i, 0, &r) == -3 && !r.writes);
    m = (struct mock){.fail = 265225};
    assert(range528_pass(&i, 0, &r) == -4 && r.writes == 265216);
    puts("range: three passes, alias, corruption, callback failures PASS");
}

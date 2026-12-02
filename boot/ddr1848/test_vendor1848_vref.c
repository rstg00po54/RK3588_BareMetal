#include "vendor1848_vref.h"
#include <assert.h>
#include <stdio.h>
static uint32_t reference(const struct vendor1848_vref_row *r, unsigned n, unsigned rank)
{
    uint32_t best = 0, v = 0;
    for (unsigned i = 3; i < n - 3; i++)
    {
        uint32_t sum = 0;
        for (unsigned j = i - 3; j <= i + 3; j++)
            sum += r[j].sample[2 * rank] + r[j].sample[2 * rank + 1];
        if (sum > best)
        {
            best = sum;
            v = r[i].value;
        }
    }
    return v;
}
int main(void)
{
    struct vendor1848_vref_row r[21], compact[21];
    struct vendor1848_vref_result o;
    for (unsigned k = 0; k < 256; k++)
    {
        unsigned ranks = 1 + k % 2, n = 7 + k % 15;
        for (unsigned i = 0; i < n; i++)
            r[i] =
                (struct vendor1848_vref_row){420 - i * 10,
                                             {1 + (i * 13 + k * 17) % 99, 1 + (i * i + 3 * k) % 75,
                                              1 + (i * 23 + k) % 80, 1 + (i * i + 11 * k) % 65}};
        assert(!vendor1848_vref_select(r, n, ranks, &o) && o.valid == n);
        for (unsigned rank = 0; rank < ranks; rank++)
            assert(o.selected[rank] == reference(r, n, rank));
        printf("%u %u %u\n", k, o.selected[0], o.selected[1]);
        unsigned m = 0;
        for (unsigned i = 0; i < n; i++)
        {
            if ((i + k) % 5 == 0)
                r[i].sample[0] = 0;
            else
                compact[m++] = r[i];
        }
        int rc = vendor1848_vref_select(r, n, ranks, &o);
        assert(o.valid == m);
        if (m < 7)
            assert(rc == -2 && !o.selected[0] && !o.selected[1]);
        else
        {
            assert(!rc);
            for (unsigned rank = 0; rank < ranks; rank++)
                assert(o.selected[rank] == reference(compact, m, rank));
        }
    }
    for (unsigned i = 0; i < 21; i++)
        r[i] = (struct vendor1848_vref_row){420 - i * 10, {65535, 65535, 65535, 65535}};
    assert(!vendor1848_vref_select(r, 21, 2, &o) && o.selected[0] == 390 && o.selected[1] == 390 &&
           o.score[0] == 917490);
    assert(vendor1848_vref_select(r, 6, 1, &o) == -2);
    assert(vendor1848_vref_select(r, 22, 1, &o) == -1);
    assert(vendor1848_vref_select(r, 21, 0, &o) == -1);
    r[1].value = 400;
    assert(vendor1848_vref_select(r, 21, 2, &o) == -1);
    puts("PASS 256 dense + 256 sparse cases, tie, maximum score, invalid bounds");
}

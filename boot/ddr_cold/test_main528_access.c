#include "main528_access.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    struct main528_access a = {0};
    assert(!main528_access_allowed(&a, 0xfd586300, 1));
    assert(main528_access_enter(&a, MAIN528_SECOND, 4));
    assert(a.rejected);
    assert(main528_access_enter(&a, MAIN528_CLEAR, 4));
    a = (struct main528_access){0};
    assert(!main528_access_enter(&a, MAIN528_CLEAR, 4));
    assert(main528_access_allowed(&a, 0xfd586300, 1));
    assert(!main528_access_allowed(&a, 0xfd586300, 0));
    assert(!main528_access_allowed(&a, 0xfd586304, 1));
    assert(!main528_access_allowed(&a, 0xfd586301, 1));
    assert(!main528_access_allowed(&a, 0x1fd586300ULL, 1));
    assert(!main528_access_enter(&a, MAIN528_PROBE, 4));
    assert(!main528_access_enter(&a, MAIN528_SECOND, 4));
    for (unsigned ch = 0; ch < 4; ch++)
    {
        assert(!main528_access_enter(&a, MAIN528_TRAIN, ch));
        for (unsigned j = 0; j < 4; j++)
            assert(main528_access_allowed(&a, 0xfe0c0050UL + j * 0x10000UL, 1) == (ch == j));
        assert(!main528_access_allowed(&a, 0xfe010044, 1));
        assert(!main528_access_walk(&a, 0));
    }
    assert(!main528_access_enter(&a, MAIN528_POST50, 4));
    assert(!main528_access_enter(&a, MAIN528_WALK, 4));
    for (unsigned ch = 0; ch < 4; ch++)
        for (unsigned j = 0; j < 16; j++)
            assert(main528_access_walk(&a, ((uint64_t)ch << 33) + 4 * j));
    assert(!main528_access_walk(&a, 64));
    assert(!main528_access_walk(&a, 1));
    assert(!main528_access_walk(&a, UINT64_C(4) << 33));
    assert(!main528_access_walk(&a, 0x104000));
    assert(!main528_access_allowed(&a, 0xf7010014, 0));
    for (unsigned ch = 0; ch < 4; ch++)
    {
        assert(!main528_access_enter(&a, MAIN528_LATE, ch));
        for (unsigned j = 0; j < 4; j++)
            assert(main528_access_allowed(&a, 0xfe0c0b00UL + j * 0x10000UL, 1) == (ch == j));
    }
    assert(!main528_access_enter(&a, MAIN528_FINAL, 4));
    assert(!main528_access_allowed(&a, 0xfe010044, 1));
    assert(!main528_access_walk(&a, 0));
    assert(main528_access_enter(&a, MAIN528_FINAL, 4));
    assert(!main528_access_allowed(&a, 0xfd586300, 1));
    puts("phase/address/direction/window guard negative tests PASS");
}

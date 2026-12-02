#include "post528_record.h"
#include "post528_handoff.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint32_t word(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
int main(void)
{
    struct lp4x_geo g[4];
    for (unsigned ch = 0; ch < 4; ch++)
        g[ch] = (struct lp4x_geo){.g = {1, 10, 3, 1, 1, 0, 16, 0, 0, 0, 16, 0}};
    uint8_t p[184], t[780], a[36] = {0}, b[132] = {0}, c[52] = {0}, d[292] = {0};
    const uint8_t *payload[] = {a, p, b, c, d};
    memset(p, 0xa5, sizeof p);
    assert(!post528_ddr_payload(p, 180, g, 15, 0x2021, 0x2021, 1));
    assert(word(p) == 2 && word(p + 16) == 0xf0000000 && word(p + 20) == 1 &&
           word(p + 24) == 0xf0000000 && word(p + 32) == 0x10000000 && word(p + 168) == 2 &&
           word(p + 180) == 0xa5a5a5a5);
    assert(!post528_atag_pack(t, sizeof t, payload));
    assert(word(t + 72) == 0x54410052 &&
           word(t + 256) == 0xded32643); /* original fixed-528 capture */
    assert(!post528_ddr_payload(p, 180, g, 15, 0x2021, 0x2021, 0) && word(p) == 1 &&
           word(p + 16) == 0xf0000000 && !word(p + 20) && !word(p + 24));
    memset(p, 0xa5, sizeof p);
    assert(post528_ddr_payload(p, 179, g, 15, 0x2021, 0x2021, 1));
    assert(post528_ddr_payload(p, 180, g, 14, 0x2021, 0x2021, 1));
    assert(post528_ddr_payload(p, 180, g, 15, 0x2021, 0x2421, 1));
    assert(post528_ddr_payload(p, 180, g, 15, 0x2021, 0x2021, 2));
    for (unsigned ch = 0; ch < 4; ch++)
    {
        g[ch].g[6] = 15;
        assert(post528_ddr_payload(p, 180, g, 15, 0x2021, 0x2021, 1));
        g[ch].g[6] = 16;
    }
    for (unsigned j = 0; j < sizeof p; j++)
        assert(p[j] == 0xa5);
    puts(
        "BF80 payload: both flags, original ATAG hash, guard bytes and eight rejection cases PASS");
}

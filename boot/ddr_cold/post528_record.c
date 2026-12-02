#include "post528_record.h"
static void le64(uint8_t *out, unsigned off, uint64_t v)
{
    for (unsigned j = 0; j < 8; j++)
        out[off + j] = (uint8_t)(v >> (8 * j));
}
int post528_ddr_payload(uint8_t *out, size_t cap, const struct lp4x_geo geo[4], unsigned mask,
                        uint32_t map0, uint32_t map1, unsigned flag)
{
    if (!out || cap < POST528_DDR_PAYLOAD_SIZE || !geo || mask != 15 || map0 != 0x2021 ||
        map1 != 0x2021 || flag > 1)
        return -1;
    for (unsigned ch = 0; ch < 4; ch++)
    {
        const uint32_t *g = geo[ch].g;
        if (g[0] != 1 || g[1] != 10 || g[2] != 3 || g[3] != 1 || g[4] != 1 || g[5] != 0 ||
            g[6] != 16 || g[7] != 0 || g[14] != 0)
            return -1;
    }
    /* V36 BF80 output is 184 bytes; the final four bytes are replaced by
     * the ATAG hash. Return exactly the existing packer's 180-byte payload. */
    for (unsigned j = 0; j < POST528_DDR_PAYLOAD_SIZE; j++)
        out[j] = 0;
    le64(out, 0, flag ? 2 : 1);
    if (flag)
    {
        le64(out, 0x10, UINT64_C(0x1f0000000));
        le64(out, 0x18, UINT64_C(0xf0000000));
        le64(out, 0x20, UINT64_C(0x10000000));
    }
    else
        le64(out, 0x10, UINT64_C(0xf0000000));
    le64(out, 0xa8, 2);
    return 0;
}

#include "post528_handoff.h"
static void word(uint8_t *p, uint32_t v)
{
    for (unsigned j = 0; j < 4; j++)
        p[j] = (uint8_t)(v >> (8 * j));
}
static void copy(uint8_t *out, const uint8_t *in, size_t n)
{
    for (size_t j = 0; j < n; j++)
        out[j] = in[j];
}
uint32_t post528_tag_hash(const uint8_t *p, size_t n)
{
    uint32_t h = 0x47c6a7e6U;
    if (p)
        for (size_t j = 0; j < n; j++)
            h ^= (h << 5) + (h >> 2) + p[j];
    return h;
}
int post528_param_pack(uint8_t *out, size_t cap, const uint8_t table[304], uint32_t type,
                       const uint8_t reserved[8])
{
    if (!out || cap < POST528_PARAM_SIZE || !table || !reserved)
        return -1;
    word(out, 304);
    word(out + 4, type);
    copy(out + 8, reserved, 8);
    copy(out + 16, table, 304);
    return 0;
}
int post528_atag_pack(uint8_t *out, size_t cap, const uint8_t *const payload[5])
{
    static const uint32_t magic[] = {0x54410050, 0x54410052, 0x54410059, 0x54410058, 0x5441005a};
    static const unsigned sizes[] = {36, 180, 132, 52, 292};
    if (!out || cap < POST528_ATAG_SIZE || !payload)
        return -1;
    for (unsigned j = 0; j < 5; j++)
        if (!payload[j])
            return -1;
    word(out, 5);
    word(out + 4, 0x54410001);
    for (unsigned j = 8; j < 20; j++)
        out[j] = 0;
    unsigned pos = 20;
    for (unsigned j = 0; j < 5; j++)
    {
        unsigned n = sizes[j];
        word(out + pos, (n + 12) / 4);
        word(out + pos + 4, magic[j]);
        copy(out + pos + 8, payload[j], n);
        word(out + pos + 8 + n, post528_tag_hash(out + pos, 8 + n));
        pos += n + 12;
    }
    word(out + pos, 0);
    word(out + pos + 4, 0);
    return 0;
}

#include "post528_handoff.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void word(uint8_t *p, uint32_t v)
{
    for (unsigned j = 0; j < 4; j++)
        p[j] = (uint8_t)(v >> (8 * j));
}
/* Nonzero words captured from the original fixed-528 complete run. */
static const uint32_t param[80] = {
    [0] = 0x130,       [1] = 8,           [4] = 0x12345678,  [5] = 5,           [6] = 0x80d0000,
    [10] = 0xd2f0d15,  [12] = 0x83c0d22,  [13] = 0x844,      [17] = 0x2016e360, [18] = 0xd,
    [19] = 0xf020000,  [20] = 0xd680000,  [21] = 0x11801f,   [22] = 0x5110,     [25] = 0x210738,
    [26] = 0x61842c,   [28] = 0x281e1e1e, [29] = 0x281e1e1e, [30] = 0xde02828,  [31] = 0x320320,
    [34] = 0x320,      [35] = 0x20000,    [36] = 0xc821147,  [37] = 0x10e43a58, [38] = 0x210210,
    [39] = 0x61842c,   [41] = 0x281e1e1e, [42] = 0x281e1e1e, [43] = 0xde02828,  [44] = 0x320320,
    [47] = 0x320,      [49] = 0x16e390f9, [50] = 0x1f47d190, [51] = 0x216960,   [52] = 0x7b0528,
    [54] = 0x281e1e1e, [55] = 0x281e1e1e, [56] = 0xd402828,  [57] = 0x320320,   [60] = 0x28320320,
    [61] = 0x3c3c,     [62] = 0x1683e8f1, [63] = 0x1f47d1f4, [66] = 0x800,      [67] = 0x1000,
    [68] = 0x2000,     [70] = 0x400000,   [74] = 0x800,      [75] = 0x2000,     [76] = 0x44000,
    [77] = 0x88000};
static const uint32_t tags[195] = {[0] = 5,
                                   [1] = 0x54410001,
                                   [5] = 0xc,
                                   [6] = 0x54410050,
                                   [8] = 1,
                                   [9] = 0xfeb50000,
                                   [11] = 0x16e360,
                                   [13] = 2,
                                   [16] = 0xf968b524,
                                   [17] = 0x30,
                                   [18] = 0x54410052,
                                   [19] = 2,
                                   [23] = 0xf0000000,
                                   [24] = 1,
                                   [25] = 0xf0000000,
                                   [27] = 0x10000000,
                                   [61] = 2,
                                   [64] = 0xded32643,
                                   [65] = 0x24,
                                   [66] = 0x54410059,
                                   [67] = 1,
                                   [68] = 0x110000,
                                   [69] = 0x8000,
                                   [70] = 0x110000,
                                   [71] = 0x8000,
                                   [72] = 0x110000,
                                   [73] = 0x8000,
                                   [74] = 0x110000,
                                   [75] = 0x8000,
                                   [76] = 0x110000,
                                   [77] = 0x8000,
                                   [100] = 0x8944060d,
                                   [101] = 0x10,
                                   [102] = 0x54410058,
                                   [116] = 0x4d707aa4,
                                   [117] = 0x4c,
                                   [118] = 0x5441005a,
                                   [120] = 0x2d726464,
                                   [121] = 0x312e3176,
                                   [122] = 0x66392d38,
                                   [123] = 0x33343861,
                                   [124] = 0x65633134,
                                   [192] = 0xcc2025a};
int main(void)
{
    uint8_t p[320], t[780], out[780];
    for (unsigned j = 0; j < 80; j++)
        word(p + 4 * j, param[j]);
    for (unsigned j = 0; j < 195; j++)
        word(t + 4 * j, tags[j]);
    assert(!post528_param_pack(out, sizeof out, p + 16, 8, p + 8) && !memcmp(out, p, 320));
    const uint8_t *payload[] = {t + 28, t + 76, t + 268, t + 412, t + 476};
    assert(!post528_atag_pack(out, sizeof out, payload) && !memcmp(out, t, 780));
    uint8_t changed[36];
    memcpy(changed, payload[0], 36);
    changed[0] ^= 1;
    payload[0] = changed;
    assert(!post528_atag_pack(out, sizeof out, payload) && memcmp(out, t, 780) &&
           memcmp(out + 64, t + 64, 4) && !memcmp(out + 68, t + 68, 712));
    memset(out, 0xa5, sizeof out);
    assert(post528_atag_pack(out, 779, payload) == -1 && out[0] == 0xa5);
    payload[4] = 0;
    assert(post528_atag_pack(out, sizeof out, payload) == -1 && out[0] == 0xa5);
    assert(post528_param_pack(out, 319, p + 16, 8, p + 8) == -1 && out[0] == 0xa5);
    puts(
        "handoff: 320 parameter bytes and 780 ATAG bytes exact; mutation and capacity guards PASS");
}

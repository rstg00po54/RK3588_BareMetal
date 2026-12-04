#include "vendor1848_voltage.h"
static const uint16_t table[64] = {166, 174, 183, 191, 199, 207, 216, 224, 232, 241, 249, 257, 266,
                                   274, 285, 294, 302, 310, 318, 327, 335, 343, 351, 360, 368, 376,
                                   385, 393, 404, 412, 421, 429, 437, 445, 454, 462, 470, 478, 487,
                                   495, 503, 512, 523, 531, 539, 548, 556, 564, 572, 580, 589, 597,
                                   605, 614, 622, 630, 641, 650, 658, 666, 675, 683, 691, 699};
int vendor1848_voltage_bounds(unsigned type, unsigned dram, uint32_t phy, uint32_t mr,
                              struct vendor1848_voltage *out) {
#ifdef DDR_COLD_ONLY
    if (type != 8)
        return -1;
#endif
    if (!out || (type != 7 && type != 8) || dram > 1)
        return -1;
    if (!dram)
        *out = (struct vendor1848_voltage){166, type == 7 ? 699 : 600, table[phy & 63]};
    else if (type == 7)
        *out = (struct vendor1848_voltage){100, 420, 100 + 4 * (mr & 63) + 179 * ((mr >> 6) & 1)};
    else
        *out = (struct vendor1848_voltage){150, 629, 150 + 6 * (mr & 63) + 120 * ((mr >> 6) & 1)};
    return 0;
}
int vendor1848_voltage_encode(unsigned type, uint32_t *value, uint32_t *code) {
#ifdef DDR_COLD_ONLY
    if (type != 8)
        return -1;
#endif
    if (!value || !code || value == code || (type != 7 && type != 8))
        return -1;
    uint32_t v = *value, lo = type == 7 ? 100 : 150, hi = type == 7 ? 420 : 629,
             step = type == 7 ? 4 : 6;
    if (v < lo)
        v = lo;
    if (v > hi)
        v = hi;
    *code =
        v > (type == 7 ? 300 : 449) ? 64 | ((v - (type == 7 ? 220 : 329)) / step) : (v - lo) / step;
    *value = v / step * step;
    return 0;
}

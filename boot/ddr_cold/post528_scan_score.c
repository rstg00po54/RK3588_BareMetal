#include "post528_scan_score.h"
int post528_scan_score(const uint32_t a[8], const uint32_t b[8], unsigned fine, unsigned coarse,
                       uint32_t record[16])
{
    if (!a || !b || !record || fine > 255 || coarse > 255)
        return -1;
    for (unsigned j = 0; j < 16; j++)
    {
        unsigned shift = (j / 8) * 16;
        uint32_t x = (a[j % 8] >> shift) & 1023U, y = (b[j % 8] >> shift) & 1023U;
        /* Original compares unsigned 32-bit result, then truncates to 16 bits.
         * Do not silently clamp negative differences or change ties. */
        uint32_t score = (x - y) * 2U;
        if (score > (record[j] >> 16))
            record[j] = (score << 16) | (coarse << 8) | fine;
    }
    return 0;
}

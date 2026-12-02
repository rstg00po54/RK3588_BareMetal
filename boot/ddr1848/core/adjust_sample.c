#include "adjust_sample.h"
int adjust_sample_valid(uint32_t s, uint32_t a, uint32_t b, uint32_t rank, uint32_t phase) {
    rank &= 31;
    uint32_t lo = (((s >> 26) | (s >> 10)) & 3) >> rank;
    uint32_t hi = (((s >> 28) | (s >> 12)) & 3) >> rank;
    if ((lo & 1) || (phase && (s & (1U << 14))) || (a & 1023) == 1023 || (b & 1023) == 1023)
        return 0;
    if ((hi & 1) || (phase && (s & (1U << 30))) || ((a >> 16) & 1023) == 1023 ||
        ((b >> 16) & 1023) == 1023)
        return 0;
    return 1;
}

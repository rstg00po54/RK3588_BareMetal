#ifndef VENDOR1848_VOLTAGE_H
#define VENDOR1848_VOLTAGE_H
#include <stdint.h>
struct vendor1848_voltage {
    uint32_t min, max, current;
};
/* v1.18 9270, types 7/8 only. Caller supplies PHY+3ec and active bank MR14 shadow. */
int vendor1848_voltage_bounds(unsigned type, unsigned dram, uint32_t phy, uint32_t mr,
                              struct vendor1848_voltage *out);
/* v1.18 1f88: clamp and quantize requested DRAM voltage, return MR code. */
int vendor1848_voltage_encode(unsigned type, uint32_t *value, uint32_t *code);
#endif

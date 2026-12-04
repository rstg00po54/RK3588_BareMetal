#ifndef LOADER_CRC32_H
#define LOADER_CRC32_H
#include <stdint.h>
/* IEEE CRC32 (RLB1 / hotload / DAP1)，保留 volatile DMA 读语义。 */
static inline uint32_t loader_crc32(const volatile uint8_t *data, unsigned size) {
    uint32_t crc = 0xffffffffu;
    for (unsigned i = 0; i < size; ++i) {
        crc ^= data[i];
        for (unsigned b = 0; b < 8; ++b)
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    }
    return crc ^ 0xffffffffu;
}
#endif

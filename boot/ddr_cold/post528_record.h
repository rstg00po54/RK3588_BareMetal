#ifndef DDR_POST528_RECORD_H
#define DDR_POST528_RECORD_H
#include "lp4x_geometry.h"
#include <stddef.h>
#define POST528_DDR_PAYLOAD_SIZE 180U
/* BF80 narrow single-rank LPDDR4X, four equal 1 GiB channels, map 0x2021.
 * Pure serializer, no physical reads/writes. map0/map1 are caller-provided
 * readbacks of primary and mirror. flag is original BF80 header flag.
 * This describes the map, NOT measured capacity or memory permission. */
int post528_ddr_payload(uint8_t *out, size_t cap, const struct lp4x_geo geo[4], unsigned mask,
                        uint32_t map0, uint32_t map1, unsigned flag);
#endif

#ifndef DDR_SECOND528_H
#define DDR_SECOND528_H
#include "probe528.h"
/* Experimental fixed-board second 89dc(H,R,1), no global address-map
 * publication, final training or DRAM access. The successful first probe
 * must be from the same cold run, not a saved result. Caller is responsible
 * for that provenance. Host-injected IO until explicit live build. */
int cold_second528(const struct cold_io *, unsigned, const struct probe528_result *,
                   struct first528_result *);
#endif

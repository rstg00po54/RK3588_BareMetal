#ifndef DDR_CONTROLLER_V5_H
#define DDR_CONTROLLER_V5_H
#include <stdint.h>
/* Host trace only. P[37], T[171], row[21], out[29] minimum. Returns count; -1 invalid. No physical MMIO. */
struct ctl_write {uint32_t offset,value;};
int ctl_pack_lp4(const uint32_t *p,uint32_t *t,uint32_t h_f0,uint32_t h_f4,
                 uint32_t bank,const uint8_t *row,uint32_t initial_5a4,
                 struct ctl_write *out);
#endif

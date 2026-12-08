#ifndef RK3588_DWC3_H
#define RK3588_DWC3_H
#include <stdint.h>

/* OTG0 controller access. No protocol state or OS logging dependency.
 * The caller owns DMA buffers, and supplies its own timeout logger. */
uint32_t rk3588_dwc3_read(unsigned off);
void rk3588_dwc3_write(unsigned off, uint32_t value);
uint32_t rk3588_dwc3_soc_read(uintptr_t addr);
void rk3588_dwc3_soc_mask(uintptr_t addr, uint32_t mask, uint32_t value);
int rk3588_dwc3_wait(unsigned off, uint32_t mask, uint32_t want, unsigned ms,
                     void (*error)(const char *, uint64_t));
int rk3588_dwc3_halt(void);
int rk3588_dwc3_reset(void (*error)(const char *, uint64_t));
#endif

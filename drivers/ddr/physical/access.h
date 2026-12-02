#ifndef VENDOR1848_ACCESS_H
#define VENDOR1848_ACCESS_H
#include <stdint.h>
/* Model-derived exact MMIO allowlist, independent of SRAM/DRAM/UART/DSU
 * preflight. write=0 for read, 1 for write. Unknown addresses rejected.
 * Not a claim of safe register values or physical access. */
int vendor1848_mmio_allowed(uint64_t address, unsigned write);
#endif

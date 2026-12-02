#ifndef MAIN_HANDOFF_H
#define MAIN_HANDOFF_H
#include "dfs_native.h"
/* Original CE24 final register writes. Checks active slots and fixed RK3588
 * PHY/CRU/GRF bases before changing anything. Does NOT publish DDR readiness. */
int main_final_registers(dfs_native *, uint64_t h);
/* Original 160C copies a 16-byte prefix then header bytes. The last 8 prefix
 * bytes are not initialized by the original function; caller specifies them.
 * This pure builder writes only a caller-owned local buffer, NOT DRAM. */
int main_handoff_record(const uint8_t *header, unsigned len, unsigned type, uint64_t reserved,
                        uint8_t *out, unsigned outlen);
/* 20CC first 40-byte UART payload, before tag publication. */
int main_uart_record(uint32_t config, uint8_t *out, unsigned outlen);
/* CF38 writes physical register addresses into caller-owned H SRAM. Does not clear other H fields. */
int main_platform_descriptor(dfs_native *, uint64_t h);
/* CED0 global handshake. Bounded poll; failure requires cold reset. */
int main_platform_handshake(dfs_native *, uint64_t h);
#endif

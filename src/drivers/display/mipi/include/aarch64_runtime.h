#ifndef AARCH64_RUNTIME_H
#define AARCH64_RUNTIME_H
#include <stdint.h>
#include <stddef.h>
/* Caller guarantees EL permission, Device mappings and powered targets. */
int a64_mmio_read32(void *ctx, uintptr_t addr, uint32_t *value);
int a64_mmio_write32(void *ctx, uintptr_t addr, uint32_t value);
uint64_t a64_counter(void);
uint32_t a64_counter_hz(void);
/* Requires a running architectural physical counter. */
void a64_delay_us(void *ctx, unsigned us);
/* Normal cacheable memory, clean to PoC before display DMA. */
int a64_cache_clean(void *ctx, void *buffer, size_t bytes);
#endif

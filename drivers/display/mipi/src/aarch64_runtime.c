// SPDX-License-Identifier: GPL-2.0-only
#include "aarch64_runtime.h"
#if !defined(__aarch64__)
#error AArch64 target required
#endif
static void barrier(void)
{
    __asm__ volatile("dsb sy" ::: "memory");
}
int a64_mmio_read32(void *ctx, uintptr_t addr, uint32_t *value)
{
    (void)ctx;
    if (!addr || (addr & 3) || !value)
        return -1;
    barrier();
    *value = *(volatile uint32_t *)addr;
    barrier();
    return 0;
}
int a64_mmio_write32(void *ctx, uintptr_t addr, uint32_t value)
{
    (void)ctx;
    if (!addr || (addr & 3))
        return -1;
    barrier();
    *(volatile uint32_t *)addr = value;
    barrier();
    return 0;
}
uint64_t a64_counter(void)
{
    uint64_t t;
    __asm__ volatile("isb; mrs %0, cntpct_el0" : "=r"(t)::"memory");
    return t;
}
uint32_t a64_counter_hz(void)
{
    uint64_t f;
    __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(f));
    return (uint32_t)f;
}
void a64_delay_us(void *ctx, unsigned us)
{
    (void)ctx;
    uint64_t hz = a64_counter_hz();
    if (!us || !hz)
        return;
    uint64_t ticks = (hz * us + 999999u) / 1000000u;
    uint64_t start = a64_counter();
    while (a64_counter() - start < ticks)
        __asm__ volatile("yield");
}
int a64_cache_clean(void *ctx, void *buffer, size_t bytes)
{
    (void)ctx;
    uintptr_t base = (uintptr_t)buffer;
    uint64_t ctr;
    if (!bytes)
        return 0;
    if (!buffer || bytes - 1 > UINTPTR_MAX - base)
        return -1;
    __asm__ volatile("mrs %0, ctr_el0" : "=r"(ctr));
    uintptr_t line = (uintptr_t)4 << ((ctr >> 16) & 15u);
    uintptr_t first = base & ~(line - 1), last = (base + bytes - 1) & ~(line - 1);
    for (uintptr_t p = first;; p += line)
    {
        __asm__ volatile("dc cvac, %0" ::"r"(p) : "memory");
        if (p == last)
            break;
    }
    barrier();
    return 0;
}

#ifndef OS_ARM64_SMP_POOL_H
#define OS_ARM64_SMP_POOL_H
#include <stdint.h>
#define SMP_POOL_JOBS 64u
/* CPU0 prepares/verifies only when every core has M=C=0. */
void smp_pool_prepare(uintptr_t addr);
int smp_pool_verify(uintptr_t addr);
/* Called only inside the scoped WBWA MMU probe; no MMIO or logging. */
uint64_t smp_pool_worker(uint64_t addr, uint64_t cpu, uint64_t deadline,
                         uint64_t result[10]);
#endif

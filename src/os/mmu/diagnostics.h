#ifndef OS_MMU_DIAGNOSTICS_H
#define OS_MMU_DIAGNOSTICS_H
#include <stdint.h>
void mmu_cpu_status(void);
int mmu_test_cpu_ready(uint64_t *saved_sctlr);
/* Only call after service-idle checks and mmu_test_cpu_ready(). */
void mmu_test_run(unsigned cache, uint64_t sctlr);
#endif

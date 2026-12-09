#ifndef ARM64_SMP_PROBE_H
#define ARM64_SMP_PROBE_H

/* Primary-core, read-only hardware snapshot. */
void smp_info(void);
void smp_start(void);
void smp_status(void);
void smp_test(void);
void smp_icache_test(void);
void smp_stack_test(void);
void smp_jobs_test(void);
void smp_async_test(void);
void smp_async_poll(void);
void smp_async_status(void);
void smp_async_submit(unsigned cpu, unsigned function, unsigned argument);
void smp_clocks(void);
void smp_speed_trial(void);
void smp_mmu_test(void);
void smp_atomic_test(void);
void smp_lock_test(void);
void smp_pool_test(void);
void smp_gic_info(void);
int smp_experiment_active(void);

#endif

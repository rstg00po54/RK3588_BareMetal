#ifndef ARM64_SMP_PROBE_H
#define ARM64_SMP_PROBE_H

/* Primary-core, read-only hardware snapshot. */
void smp_info(void);
void smp_start(void);
void smp_status(void);
void smp_test(void);
int smp_experiment_active(void);

#endif

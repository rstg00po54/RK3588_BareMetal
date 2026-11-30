# Isolated secure-master DSU diagnostic, fresh cold boot only

Actual board capture 20261130-065325: CE24 experiment returned zero,
18 writes checked and expected CRU/PHY/GRF readbacks; all six DRAM
reads still ABORT. Do not combine CE24 and this experiment.

Vendor disassembly: 10598 calls 9904, 1059c branches on nonzero,
105a0 calls 9a0, then 105a8 calls 10528. At 9a0 the firmware reads
FF000010 and conditionally configures FD5F8098 (meaning unresolved);
9c8..9dc clears four DSU region controls unconditionally.
The independent path has not reproduced that early sequence.
Do not copy the broad vendor region-disable behavior.

Upstream TF-A RK3588 drivers/secure/secure.c, secure_fw_master_init,
identifies DSU MST1 as the secure master and MST0 as nonsecure;
secure.h and rk3588_def.h identify register layout and base. The
new experiment leaves region controls and nonsecure permissions
unchanged. It temporarily applies the documented secure-master
configuration, performs exactly one EL3 read of the existing
scratch address, restores original policy, checks restoration and
stops. No DRAM stores, DDR firewall changes, or storage writes.
No OS may be running, no valuable memory may be present. Do not
run on warm hardware or retry on partial state. A stalled MMIO or
DDR transaction can prevent restoration; cold power-cycle required
after every run. This is a diagnostic, not production security policy.

Actual isolated native test: success/abort restoration, 22
precondition faults, two dropped writes PASS. Clang AArch64
object compilation passed. Full link and hardware untested.
Build only with reviewed cold signature and DDR528_DSU_SECURE_DIAG,
mutually exclusive with LATE/GRF diagnostics. Existing cold guard
and map publication still run first. Expected logs:
[DSU] original permission restored, then READ returned or STILL ABORT.
Neither a returned value nor this test proves DRAM data integrity.

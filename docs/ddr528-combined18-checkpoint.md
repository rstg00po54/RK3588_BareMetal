# Combined18 checkpoint and pulse-only result

UART 20261130-074248: 144 unique complete records, 5184 reads,
496 errors, 648 groups, 62 stable wrong, zero variable; all errors
are 1->0. Patterns 0..5 error counts 152,48,0,0,296,0.
All four pulse-only AFC readbacks stayed 1. DSU restored.
Use GRF=4 without PHYPOST as comparison baseline (prior one-run
result 368 errors). No causality from single cold boots.

Original v1.18 SHA 8d5e55ebf63d94618b448b79757b1f07733fd076:
real instruction words retrieved via base64 and decoded with
LLVM for 41b8..4470, 4a0c..4dbc, 3114..3180 and 1e48 entry.
41b8 mask is stack+0xb0; w23 is low byte of final stack argument,
not the training mask. 44ec branches to 4a0c if bit4 set.
4d40 -> 4a18 -> call 1e48 -> 44f0 on success when w23 !=0.
1e48 returns zero without MMIO for descriptor word0 <=799.
3114 sets C+280 bit31 if clear; sets C+208 bit0 and toggles
bit4. 3154 restores C+280 as requested, clears C+208 bit0,
toggles bit4. Combined mask executes one common entry/exit.
Existing CA/MODE8 separately call these wrappers; CA also
clears PHY+b0 bit23 and PHY+160 bit0 and pulses PHY+50
before MODE8 re-enters. Experimental hold omits that
intermediate cleanup and extra between-call MRR checkpoint.
CA's final sample recheck retained. MODE8 accepts held state
only for the known idle starting conditions and restores once.
Not a full instruction-equivalent 41b8 implementation; assumes
low-frequency descriptor condition for skipped 1e48 and retains
earlier simplified training arithmetic.
Opt in DDR528_COMBINED18_DIAG with GRF comparison, no PHYPOST.
First run from physical POR and reviewed cold signature only;
existing SRAM-only guards, no storage access. No completed full
build or silicon validation of this new option yet.

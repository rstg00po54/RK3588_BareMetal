# Second-pass hardware readback and post-second checkpoint

Board log 20261130-020302: second rc=0, stage=17, channel=4.
All channels MSTR=01080002, STAT=1, MAP0=0000003f,
MAP1C=1f1f0707, DFISTAT=1, PHY4=489606c0,
PHY+0xb4=5dfc0200 / 5dfc01fd / 5dfc01fb / 5dfc01f8.
Previous readback check required MAP0=3f3f3f3f, thus all
four channels rejected. Corrected fixed-board expectation to the
exact measured 0000003f; no change to MMIO write sequence.
Upper bits not retained; field definition not independently verified.
Readback alone does not establish usable DRAM.

New diagnostic calls original first-probe CA and mode8 C helpers
separately after second pass, on each channel. After CA and after
mode8, verify MRR rank1: MR8=12, MR12=5c, MR14=5c.
MR14 is the programmed value, not previously measured in this
stage; MR5 logged but not gated. Failure stops without further work.
Vendor a9d0..aa04 calls 41b8 with w6=18 (combined mask);
this checkpoint is intentionally not an exact implementation of
that combined path, nor of later training modes. No system map or
DRAM address accesses.

Default output now stage markers and summaries; optional
-DDDR528_COMPACT_TRACE restores per-transaction logs. Less UART
output changes timing; full trace still available to diagnose a hang.
Live code and makefile Git blob SHA:
bbecc0142d43e24254a2a797223c7ef017f96cc5
019a840953ae11b1b74be29e9f8bd9d514024318

Actual local tests using the reconstructed repository source:
- second528 native: 776 writes, 482 reads; 40 injected stage/channel
  failures + 4 input rejections PASS.
- second528_plan: 1159 rejected inputs PASS.
- extracted post-second orchestration host test: 4-channel mock
  PASS, 64 injected failures stop PASS. Stub training and MRR;
  not an original-instruction or silicon equivalence test.
- AArch64 Clang/LLD locked 29668 bytes; signed summary 33076
  bytes; signed full trace 33636 bytes. No relocations, zero BSS.
  GNU toolchain unavailable locally. Signed main stack usage 1344
  bytes static; not a complete dynamic stack proof.

Run board experiment only from a fresh cold boot via pure SRAM
monitor, existing cold signature. See ddr528-second-live-test.md
for commands. Expect second readback faults=0 then POST stages
0x301 CA, 0x302 MRR, 0x303 mode8, 0x304 MRR. Final line
POST SECOND CA/MODE8 DIAG PASS requires mask=15. This is the
next physical evidence needed, not a full DDR initialization.

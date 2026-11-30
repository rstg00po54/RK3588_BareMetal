# Whole 89dc differential checkpoint

Original v1.18 SHA1 26e6d5213061dde0d8cb9aceb322c4706b864365.
Offline only; no target MMIO or storage operation.

Executed cf38 and the parameter generator, then the original 89dc
for each fixed 528 MHz mode with all four channels active. Initial
register seeds match the existing native first/second tests:
CRU 280=104, 304=165, 594=80; per PHY 0=44005011,
a1c=20820, b0=2000017e, b8=2640, others default zero.
ACKs scripted; DFI read at 29c0 returns 0, initial start and
post-switch wait return 1. PLL lock supplied at +18. Timer and
printf stubbed; no actual electrical or timing-margin model.
An earlier isolated second-pass run with different seeds and
unsatisfied PLL lock ran 42435 instructions/4478 reads/776 writes.
Use the matched-seed result below for differential verification.

Mode0: original 10335 instructions, 462 reads, 760 writes, rc=0.
Mode1: original 10459 instructions, 482 reads, 776 writes, rc=0.

Actual GCC native compilation of both implementations and local
mock harnesses, using the same initial seeds. Corrected source
blob hashes verified against branch:
first528.c 5fcedeecf9555876c32fd5ceee770f40726ba490
second528.c b142364a92f13c5e64fe680eb32ec045f28edfe3

Original store instruction at 61ec writes PHY+a94=9 for all
four channels in both modes. Previous C prefix wrote PHY+bf4=9.
For mode1, zero-based write indices 14,147,280,413 differed.
Correcting the address changes exactly those four native trace
entries. Before correction, 45/49 16-write blocks matched.
After correction 49/49 match. Mode0 after correction 48/48
blocks match (760 writes). Block hashes are FNV-1a32 over
little-endian address/value u32 pairs, not a proof of exact
equality. Both corrected C source files also compiled to
freestanding AArch64 objects with Clang. No full linked firmware
test. Native test assertions updated to check a94 instead of bf4.

The new repository runner compares exact entries, but has not
yet been invoked end-to-end with a full checkout and blob in
one runtime. Original interpreter and native C trace/hash tests
were actually run separately.

    node tools/ddr-v118-full89dc-compare.js
    node tools/ddr-v118-second-trace.js reference/rkbin/bin/rk35/rk3588_ddr_lp4_1848MHz_lp5_2400MHz_v1.18.bin --full89dc --first89dc
    node tools/ddr-v118-second-trace.js reference/rkbin/bin/rk35/rk3588_ddr_lp4_1848MHz_lp5_2400MHz_v1.18.bin --full89dc

Still missing: outer main entry/flags and exact transitions
between the two passes, complete 50bc/1174/c6ec path, later training
and finalization, complete delay and read semantics, permissions,
continuous original vs C trace and silicon validation. The
isolated c6ec run returns six writes after 188 instructions but
several timing descriptor fields were seeded zero. Do NOT replay
that table on hardware. Recover real descriptor fields first.
Do not call the corrected partial firmware a completed DDR init.
No new board testing requested until the unresolved steps are
reconstructed and a reviewable coherent build exists.

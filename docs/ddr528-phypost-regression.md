# PHYPOST regression: 2026-11-30 07:37 UART capture

Host-parsed 144 unique mode/pattern/address records; the pasted UART
text contains one rotated segment, joined at the split REPEAT reads
line. Results (reads / errors / stable wrong / variable groups):
- baseline 5184 / 600 / 75 / 0
- GRF=4 5184 / 368 / 46 / 0
- GRF=4 + PHYPOST 5184 / 3192 / 399 / 0
These are single cold boots per condition, not confidence intervals.
All four AFC readbacks 1 -> 0x2ef, map and DSU restoration succeeded.
At 0x020006a0 immediate expected -> first bad:
a7c398d1 -> ffffa7c3; 583c672e -> 98d5583c;
ffffffff -> 672affff; 00000000 -> ffff0000;
55555555 -> 00005555; aaaaaaaa -> 5555aaaa.
This is consistent with a 16-bit beat displacement/stale halfword,
not proof of physical write versus read failure.

The original v1.18 instructions aa14..aa3c, aa78..aab0 were
rechecked with LLVM disassembly. aa68 calls 3af4; aabc calls 6da4,
which prepares channel/geometry arguments and tail-branches to
10e4 (calls dac, 10070, 100b0, eb0; likely reporting, not proven
entirely free of MMIO). Combined 41b8 mask 0x18 not reconstructed.

Do not enable full PHYPOST for normal use. The new PULSE_ONLY
experiment retains GRF=4 and the initial PHY update pulse but makes
no AFC or B4 writes; the write guard enforces this. Expect AFC=1
unchanged. Compare with GRF-only and full PHYPOST observations.
If pulse-only resembles GRF-only, AFC/latch pair is implicated;
if it resembles regression, investigate the pulse/context first.
No silicon conclusion from this experiment until measured.
Fresh physical cold boot, existing signature, SRAM-only diagnostic,
no storage writes. Full link and silicon test pending.

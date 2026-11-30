# Fixed 528 MHz original late scan checkpoint

Offline only. Original v1.18 SHA1 26e6d5213061dde0d8cb9aceb322c4706b864365.
Executed original main again with --main-528 --main-complete --audit.
142309 interpreted instructions, 7640 MMIO writes, return 0 in ideal model.
Audit records actual store instruction PCs and call arguments. Enabling
audit does not change any of the 7640 address/value pairs.

After the first DDR store, writes [3704,7600) are four repetitions of
974 writes per channel. For channel0, zero-based half-open intervals:
  [3704,3708) ccb4 pause
  [3708,4000) first sweep, including 15 mask10 calls at a3a4
  [4000,4014) acdc mask10
  [4014,4512) second sweep, including 15 mask10 calls at b62c
  [4512,4673) b6d8 mask18 (161 writes)
  [4673,4678) cd78 resume
Channels 1/2/3 repeat with +974/+1948/+2922 indexes.
All 128 calls to 41b8 have final argument w7=0 on this path.
The 124 mask10 calls execute shared entry/exit only (14 writes each
in this modeled state), NOT the earlier CA/MRR scanning body.
Both sweeps use 15 candidate encodings in this trace:
  0200 8200 10200 18200 20200 28200 30200 38200
  0a00 1200 1a00 2200 2a00 3200 3a00
First changes PHY+b48/b4c; second changes PHY+b00..b3c.
These are one path's candidate values, not safe hardware constants.
The observed winner depends on the supplied synthetic samples.
Original after scan:
  [7600,7618) bb34 final map
  [7618,7622) four channel +24 hiword writes
  [7622,7640) ce24 (18 writes), then return.
The 40 final writes are not newly implemented in this checkpoint.

## Recovered modules and actual tests
post528_scan_boundary.c: ccb4/cd78 save/disable/restore and fixed 528
mask10 shared entry/exit. LLVM disassembled actual original instructions.
Native GCC verified 4+14+5 ordered writes against reference values
for each of four channel address mappings (92 total checked writes);
timeout and wrong-channel guards PASS. Freestanding AArch64 clang object
2688 bytes. Exact local Git blob SHAs match remote:
 acde0c42c7e347f3b2d830651296776100a1afc3 source
 99636c3b4ed79874cda6ce2d9c84ddeca9e12ebd header
 fe0837d97f2b6811e30a77de814b4e5abce87cdf test
post528_scan_score.c: original second-sweep b64c..b6ac loop.
Reads low/high 10-bit samples from 8 packed words per side, computes
unsigned 32-bit (a-b)*2, compares strictly greater to saved 16-bit
score, truncates to 16 bits on update, stores fine and coarse bytes.
Underflow is intentionally preserved for instruction equivalence,
not established to be physically meaningful. Four independent
original instruction runs (384/336/369/384 instructions) generated
64 expected lane records; native GCC matched all 64 exactly.
AArch64 clang object 992 bytes. Verified source/header/test Git hashes:
 7f4f371f0d9d8c16134e866ad8533ad19450a2e7
 c2fa9419360fb5c1c55a8b8752f51e88f63db4d5
 a84fcceea736fed0021240fa1b07f1bc534a91fb
Original loop reproducible via analyze(blob,{score:{a,b,old,fine,coarse}}).

    node tools/ddr-v118-second-trace.js reference/rkbin/bin/rk35/rk3588_ddr_lp4_1848MHz_lp5_2400MHz_v1.18.bin --main-528 --main-complete --audit
    cc -std=c11 -O2 -Wall -Wextra -Werror boot/ddr_cold/post528_scan_boundary.c boot/ddr_cold/posttrain.c boot/ddr_cold/test_post528_scan_boundary.c -o /tmp/test-boundary
    /tmp/test-boundary
    cc -std=c11 -O2 -Wall -Wextra -Werror boot/ddr_cold/post528_scan_score.c boot/ddr_cold/test_post528_scan_score.c -o /tmp/test-score
    /tmp/test-score

Still missing: first sweep's result selection, both complete sweep
loops and readback provenance, per-lane final application, w7=0
combined mode8 entry, complete native continuous trace, full firmware
link, physical validation. All new modules are offline-only, unlinked.
No causal proof that omitted late scanning explains previous data
corruption. No new board test is requested.

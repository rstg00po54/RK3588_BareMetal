# Late two-sweep recovery

Original v1.18 SHA1 26e6d5213061dde0d8cb9aceb322c4706b864365.
Fixed 528 MHz type8, single-rank, four-channel board only.
No target IO, not linked into live image.

First score loop a3c8..a45c, aca0..acb0: two independent sums of
8 low or high 10-bit sample differences, modulo 16 bits. Replace
record only when unsigned score strictly exceeds saved score.
Records: fine low byte, coarse next byte, score upper halfword.
Five original-instruction vectors, 10 exact group records tested
by native GCC, including old-score rejection, ties, unsigned wrap.
Second score uses prior recovered b64c loop (per-lane score twice
difference, compare 32-bit unsigned before truncating to 16 bits).

First sweep: initialize PHY+b00..b44 using fffc45ff keep mask, OR
200. Enumerate fine/coarse 0..7 skipping both nonzero (15 choices).
Each candidate writes b48,b4c, pulses bit24 and calls shared mode10
shell. Read packed A/B samples in original interleaved lane order.
Apply independently selected two group records, pulse.
Second sweep: write 16 lane parameters at b00..b3c with fffc47ff
keep mask, pulse and shared shell for each of 15 choices. Select
each lane separately, write 16 selected values, pulse.
First and second loops use live read callbacks, not replayed
constant result data. The caller must establish paused context.

Actual original runs: zero sample model, and scanSamples model
with candidate-dependent synthetic lane values only at scoring
load PCs a3e4/a3e8/b664/b668. Original returns 0 in both models,
7640 MMIO writes. Native tests compiled locally with GCC -O2
-Wall -Wextra -Werror. Original 804 CH0 address/value pairs for
each model exported in lossless dictionary encoding, decoded
locally and compared directly to native trace files. BOTH exact
sequence comparisons PASS (1608/1608 address/value pairs).
First 292 writes, middle shell 14, second 498. FNV1a32 hashes:
zero 587ecf01 / 63f7e74d / e7fd134d;
vary b28cb131 / 63f7e74d / 60823785.
Synthetic selected groups both 18200; selected lanes:
10200 18200 20200 28200 30200 38200 a00 1200
28200 30200 38200 2200 2a00 3200 3a00 20200.
These are explicitly NOT real silicon settings.
AArch64 clang freestanding object 2904 bytes, maximum own stack
frame 192 bytes (not total call chain). Native and cross builds
are separate from full firmware. Uploaded Git blob hashes match:
post528_scan_sweep.c ca6561eef2ed3f0b8e09d33d199adc73cd0cf96a
post528_scan_sweep.h 8277c25a03e33d8eafb1e952af3d54a5cea8021e
test_post528_scan_sweep.c d673758d637031063b8e59a5f388f18c23a43d6e

    cc -std=c11 -O2 -Wall -Wextra -Werror boot/ddr_cold/post528_scan_sweep.c boot/ddr_cold/post528_scan_boundary.c boot/ddr_cold/post528_scan_score.c boot/ddr_cold/posttrain.c boot/ddr_cold/test_post528_scan_sweep.c -o /tmp/test-sweep
    /tmp/test-sweep
    node tools/ddr-v118-sweep-compare.js

The repository Node runner was authored but not executed end to
end in the same checkout; original and native traces were actually
compared locally by lossless export. Current exact sweep tests
cover CH0 only, not all channels, arbitrary initial register states
or physical hardware. Remaining late channel path: 4 pause writes,
804 sweep+middle writes, 161 mask18/w7=0 writes, 5 resume writes.
Boundary pieces already have isolated tests. The 161-write path
and whole 974-write channel orchestration remain unverified.
Final mapping/ce24 and full cold path differential, full link and
silicon validation still pending. No new board test requested.

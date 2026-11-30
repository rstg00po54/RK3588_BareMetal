# Fixed 528 MHz late channel integrated differential

Original v1.18 SHA1 26e6d5213061dde0d8cb9aceb322c4706b864365.
Offline reference, no target I/O. Scope: fixed LPDDR4X type8, FSP0,
single rank, 1GiB/channel, four channels.

At original b6d8 the mask18/w7=0 branch skips CA, enters MODE8.
Its 161 writes match the existing cold_train528_mode8 implementation
with the modeled pre-state: PHY+4=20,+8=800000,+10=0,+14=2f,
+50=0,+b0=2ef61,+b8=210,+a24=2, coarse regs zero;
period 511, raw words e000d8 for first nine, final zero.
No new MODE8 algorithm required. Original 3af4 at b154 returns
without writes in this fixed-528 path.

post528_late_channel combines pause (4 writes), first sweep (292),
middle shell (14), second sweep (498), MODE8 (161), resume (5).
Total 974 writes/channel. No resume after failure; requires cold
reset. Wrapper has no physical backend and is not linked in live image.
Existing post528_late.c (CE24) and test_post528_late.c unchanged;
new source names end in _channel.c to avoid collision.

Actual original continuous trace executed separately for zero and
candidate-dependent scripted samples. All 4 channel streams were
confirmed exactly equal after reversible channel address normalization.
Native GCC -O2 -Wall -Wextra -Werror tested 8 cases; each returned
stage7, 974 writes, 960 scoring reads, period511. Exported original
170 boundary/MODE8 pairs and previous exactly verified 804 sweep
pairs were compared entry by entry in local Python with all 8
native streams after the same normalization: 7792/7792 matched.
FNV1a32 (actual physical register address/value pairs) for channels:
zero 94b5c23a a2575f1b a4a69108 ec612251
vary d6281ca2 ba775d63 433f2c40 fe37d799.
Also MODE8 timeout stops at stage5 without resuming C+180.
AArch64 freestanding wrapper compiled, 1648-byte object, own
stack frame 80 bytes (not complete call chain).
Uploaded Git blobs verified equal to local tested files:
post528_late.h 83470cebbe96c32bcc2e663718950f519bd03118
post528_late_channel.c dcdf5826b914d04cbfd7b5a5a1c9fa4b69834390
test_post528_late_channel.c b7e28ffbdc1f896c3b5377dabdfd984f5dad3de4

    cc -std=c11 -O2 -Wall -Wextra -Werror boot/ddr_cold/post528_late_channel.c boot/ddr_cold/post528_scan_sweep.c boot/ddr_cold/post528_scan_boundary.c boot/ddr_cold/post528_scan_score.c boot/ddr_cold/posttrain.c boot/ddr_cold/train528_mode8.c boot/ddr_cold/test_post528_late_channel.c -o /tmp/test-late-channel
    /tmp/test-late-channel
    node tools/ddr-v118-late-channel-compare.js

The new Node runner is not yet run end-to-end in a single checkout;
the exact comparison above was performed by separate actual original
and native runs. Not a physical or timing validation.

Final 40 MMIO writes of the original path:
[7600,7618) bb34 map publication (existing map528_publish)
[7618,7622) b904/b90c/b914/b91c: four channel descriptor pointer+24
stores 20002000 at fd800024, fd804024, fd808024, fd80c024.
b924 calls 20cc; its disassembly builds ATAG-style records (magic
54410050 and 54410052), no MMIO writes in this model.
[7622,7640) CE24 (existing post528_late).
b94c calls 160c with x0=104000, x1 pointing to descriptor SRAM,
w2=130; further handoff data writes need analysis. Do not assume
a successful MMIO comparison covers the DDR or SRAM handoff data.
Final integrated differential and exact temporary-memory-test
ordering remain open, as do continuous pre-store native comparison,
full firmware link and hardware validation. No new board testing.

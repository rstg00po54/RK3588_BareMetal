# Continuous native fixed-528 cold path checkpoint

Offline only. No hardware I/O, no storage operations, no physical DDR
backend. Original v1.18 SHA1 26e6d5213061dde0d8cb9aceb322c4706b864365.
Scope: four-channel, 1GiB/channel, single rank, type8, FSP0, 528MHz.

## Native continuous execution

The actual GCC native program trace_main528.c now links 24 C translation
units and runs in one process with one retained MMIO mock:
initial two map clears, cold_probe528 (first 89dc and geometry),
cold_second528, four CA-hold/MODE8-held calls with AFC/B4 updates,
CH0 MR5, 50bc, four-window walking-bit, four late-channel scans,
map publication, four descriptor writes, ATAG callback, CE24 and
parameter callback. Two complete runs returned zero, 7692 raw MMIO
writes each. 256 temporary-memory operations, 960 score samples per
channel, two ordered handoff callbacks. Original interpreter returned
zero, 7640 writes in both sample models.

Actual native cumulative write counts:
  initial map clear + first probe: 1878
  second pass: 2654
  four post-second channels + MR5 + 50bc: 3756
  late channels: 4730,5704,6678,7652
  ATAG callback: 7674
  final parameter callback: 7692
The 52 extra native MMIO writes are:
  16 first CA final MR12 verification writes,
  20 first-probe post-MODE8 PHY pulse writes,
  16 second CA final MR12 verification writes.
No removal from real C execution. The normalizer removes only these
specific indexed address/value pairs and rejects altered extras.
The original continuous model did NOT take the extra pulse branch
at aa08 (observed stack word x29+d0 = fffffffb); do not infer that
the branch is never taken on silicon or that this stack word is
the configured 528 MHz frequency. The interpreter's context and
branch provenance need further review. The independent original
disassembly checks the word against 532. No live pulse change here.

After normalization the entire original vs native write stream
matches SHA-256 in both models (LE u32 address + LE u32 value):
model0 cf77f0a9ccc5d29ab084265d4ae04edf79e3293db1e31dd48fe122a6e840aace
model1 8a954ea3187a82b3ce638934590b3f32e4a8cfcac8f1a39f53749c590384916e
Before first DDR store the normalized 3704-write stream:
380bfa5b05d866a4eecbb91b1bf61d9c38f190169f75217b984cc90a7d90c70f
FNV1a32 5008337f. Original executed in connector runtime, actual native
GCC output hashed locally. Not a literal entry-by-entry comparison
of the entire stream in a single runtime. New Node runner compares
exactly entry by entry, but has not yet been run with full checkout
and original blob in the same runtime. Local normalizer logic tested
against actual native trace and rejects modified extra write.
Verified all 16 pre-store implementation source Git blob hashes
and their relevant headers against repository; late/final modules
match previously tested blob hashes. New continuous test source
c56c7d4d34f58030f0a0b8f056ca41632abf457f.

## First memory test recovered

Original instruction execution recorded ac20 stores and ac44 reads:
four windows 0, 8, 16, 24GiB, 16 words walking-one, read whole group,
then 16 words inverse walking-one, read whole group. All four windows
had identical relative addresses/values/order, 128 writes, 128 reads.
All 256 operations occur after 50bc and before late training, not
after final system map. Windows are temporary mappings, NOT valid
final physical 4GiB layout. Offline callback-only implementation
post528_walk_reference. Native GCC tests 256 ordered operations,
all 256 single callback failure injections, local alias, corruption,
bad argument. Stops at first mismatch (deliberately stricter than
original success-path reference). This test does not detect aliases
between different channel windows because they are tested sequentially,
nor cover all 32 data bits or all RAM. No physical callback supplied.
Freestanding AArch64 Clang compiled 1248-byte object, own stack
frame 112 bytes. Source/test/header Git hashes match local:
a3f58eed9c5835457c62fb255af7aab77cda98a7
033926bb90d024834592dcbb5c0d739aed840b25
1d0489c55ae2a2d57df14a949ee97ef77a88af78

## Explicit model limitations

The C mock initially mirrors original raw MMIO command-word state
and scripted PHY/DFI/MR replies. For guarded finalization it models
MAP0 reserved-bit read masking, hiword writes and explicitly seeds
the measured CRU+858/+864=200 and per-channel GRF+1c=10 state.
Those are mock assignments, not additional target writes. This is
not yet a continuous hardware-accurate state model; the final
callbacks use dummy 780/320-byte buffers and verify only order and
length, not real payload generation. The independent serializer
test is not a replacement for integrated real handoff generation.
Original debug buffer not implemented. Delay durations, read
semantics and all failure paths not equivalent by MMIO write hashes.
The current live image remains unchanged. No full firmware link,
SRAM footprint/stack budget, temporary-window access permission
proof, final real DDR integrity or DDR execution verification yet.

    node tools/ddr-v118-main528-compare.js
    cc -std=c11 -O2 -Wall -Wextra -Werror boot/ddr_cold/post528_walk.c boot/ddr_cold/test_post528_walk.c -o /tmp/test-walk
    /tmp/test-walk

Next: construct target entry from verified modules with narrow
stage-specific write guards and bounded abort-aware memory callback;
derive handoff payloads and resolve original low-frequency pulse
branch/readback provenance before hardware testing. First perform
a full SRAM firmware link, inspect ELF map, image and worst-case
stack, run host regression and ensure failure cannot resume traffic.
No new board test requested.

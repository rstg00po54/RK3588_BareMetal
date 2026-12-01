# Physical A/B scratch milestone

Board log 2026-12-01 020119, commit e040382:
cold signature and 24 MHz timer PASS, four-word DSU prelude PASS,
first/second init and four-channel early training PASS.
All 64 sampled words correct before/after bypassed late phases.
Map readback and CE24 readback PASS, 64 final words correct before
CE24 and after CE24, flow rc 0, late trained mask 0, bypassed mask f.
Three 4KiB scratch patterns PASS, diagnostic errors 0, status 528f0010.
DSU restore rc 0, pending 0. This proves sampled read/write under the
temporary DSU configuration, not access after restoration or full RAM.

Prior late scan with retention of 20 tap fields still corrupts new
writes per channel (16/16 words), while not-yet-scanned channels pass.
The bypass is a fixed-board A/B baseline, not a vendor-equivalent fix.
Do not enable later training until the zero-score cause is resolved.

Next optional DDR528_RANGE_TEST:
1 MiB at 0x02000000, 4 KiB each at 0x04000000, 0x08000000,
0x10000000. Exact address guard, no high address or MMIO test.
Destructive isolated bare-metal experiment only; read probes are
not proof of mapping. Three patterns, all regions written before
verification, reversed read order for inverse pattern. 265216
writes and 265224 reads per pass. Stops on first error.
Status 528f0011 means sampled range passed; 528f00f0 means range
callback or data failure; physical abort codes remain unchanged.
Native GCC tests passed three patterns, alias, corruption and
callback failures; Clang AArch64 module compile PASS (756 bytes).
Git blobs matched local tested sources. Full integrated firmware
not re-linked locally for this checkpoint; GNU board build pending.
No capacity, retention, thermal, boot payload or post-restore
access claims. No flash writes. Keep the successful baseline
available without the new range flag.

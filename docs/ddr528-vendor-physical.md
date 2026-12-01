# Direct-db baseline confirmed; controlled vendor physical alignment

User's direct CODE471 board log 2026-12-01 031033 and continuation:
direct timer PASS, cold signature PASS, DSU prelude PASS, map and CE24
PASS, 4 KiB scratch PASS, three RANGE passes (0x40c00 writes and
0x40c08 reads each), status 528f0011, DSU restore rc 0/pending 0.
The 1036 KiB sampled memory passed under the bypass baseline.
No full capacity, long retention or post-restore DDR access claim.

New VENDOR_PHYSICAL=1 requires DIRECT=1, builds into separate
out/ddr528-vendor-direct. It removes the same 52 known extra writes
as host-only DDR528_VENDOR_TRACE, but preserves all other safety
checks, original late scans, half-period MODE8, MMIO whitelist, and
cold signature. It cannot be combined with skip/retain experiments.
The physical gate checks initial fresh words, logs retain and fresh
after each completed late channel and refuses final mapping if
any diagnostic errors accumulate. Existing mode8 result logging
uses collected data only. If finalization succeeds the original
4KiB scratch test runs; status 528f0000 indicates this sampled pass,
not full capacity or complete vendor equivalence. Handoff skipped.

Executed scoped native GCC tests using stub first init, geometry
and MR transactions: baseline 1104+968, host-only 1068+952,
physical-alignment 1068+952 writes. Host and physical alignment
write traces byte-for-byte identical (2020 writes; trace log also
includes one summary line; SHA256 97350953dcdbcccf5d1622dee77f481250117bea6fd6137d3891929ab8058948).
Both changed training modules compile for AArch64 freestanding.
Full linked new image and 7640-write full replay not tested here.
No new MMIO addresses. Do not infer that removing the extra writes
necessarily fixes the third-pass bug.

Build:
~~~sh
make -f boot/ddr528-physical.mk DIRECT=1 VENDOR_PHYSICAL=1 direct-pack -j$(nproc) \
LIVE_CPPFLAGS='-DDDR528_COLD_SIGNATURE=\"/tmp/rk3588-ddr528-cold.h\" -DDDR528_ALLOW_TEMP_WALK -DDDR528_VENDOR_DSU_PRELUDE -DDDR528_PHASE_MEM_DIAG'
~~~
Fresh MaskROM only:
~~~sh
sudo rkdeveloptool db out/ddr528-vendor-direct/rk3588-ddr528-direct.bin
~~~
Keep the old DIRECT=1 baseline image for comparison.

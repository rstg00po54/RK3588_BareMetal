# A/B range milestone and late-component isolation

Physical log 2026-12-01 020821, second run: flow rc 0, late
trained mask 0, bypassed mask f, scratch PASS, three RANGE passes,
each reads 0x40c08 and writes 0x40c00, status 528f0011,
DSU restore rc 0/pending 0. 1036 KiB distinct sampled bytes.
Not full capacity, retention, or access after DSU restore.

Preserve the prior DDR528_SKIP_LATE_TRAINING + DDR528_RANGE_TEST
baseline. New optional DDR528_LATE_SPLIT is incompatible with RANGE
and requires the bypass, phase diagnostics and reviewed cold signature.
Uses existing per-channel late MMIO whitelist, no new addresses.
Channel 0: pause/resume only.
Channel 1: first sweep with its inner shell, then resume.
Channel 2: both sweeps and intermediate shell, then resume, no MODE8.
Channel 3: MODE8 only within pause/resume.
Fresh data checks in all four temp windows after each completed subset.
Any callback/phase failure halts. Data mismatches are counted to
compare independent channels; do not execute final map or payload.
Final gate returns -93 unconditionally, status 528f0012 means
diagnostic completed, NOT DDR initialization pass.
Each channel differs physically; if results differ, repeat on a
common channel to confirm causality. Full split image not yet linked.

Native GCC regression: existing 20 retain cases + four subsets and
invalid channel PASS. AArch64 Clang module compile PASS. Tested
source hashes verified against repository:
post528_late.h 2313a9c95c45a65ea8e52e08f8804eb80230af28
post528_late_channel.c 2998689560ba55f01abcd4a2aee2228a5ee9e488
test_post528_late_retain.c 2a9e7569d797f41813f59b9a0b8b31cd3ea6ecaa

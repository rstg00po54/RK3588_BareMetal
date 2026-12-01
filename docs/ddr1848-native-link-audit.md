# Native DDR1848 composition and SRAM link audit

2026-12-01. Entire callback-only high-frequency path actually compiled and
executed with original V36 native helpers and scripted status registers:
4 successful models (46,761 synthetic MMIO events each, plus 256 temporary
DRAM accesses and 22 CE24 final-register events per case). No helper
fallback. Four channels reached V1848_DONE and BB34 map stage 3.
Two additional models deliberately refused aperture approval or corrupted
walking-bit data, stopping before any late training. These are synthetic
status/DRAM replies, not original continuous differential traces or
physical hardware proof. CE24 was already available in V36 and is called
after successful composition in the model and link audit only.

First real freestanding link exposed an undefined memset, now supplied by
a small freestanding implementation. Measured with clang -Oz and LLD:

- Non-LTO code+rodata 61,528 bytes; BSS + 16 KiB stack 33,740 bytes.
- LTO code+rodata 53,444 bytes; BSS + 16 KiB stack 33,736 bytes.
- LTO with 4 KiB stack still exceeds 64 KiB (74,892 bytes sections).
- Prefix-only LTO with 4 KiB stack: 57,576 bytes sections (link-only;
  stack high-water and actual entry/backend overhead not established).
- LTO split layout fits: code end 0xff00e0c8, state starts 0xff011000
  and ends 0xff0193d0. Keep 16 KiB stack. This is a **link-only** audit,
  with no physical entry, UART, fault-vector, MMIO policy or wrapper.

The existing direct and monitor slots are each limited to 64 KiB in
physical528-link.ld. Do not enlarge the packing limit or load this audit
ELF as a boot image. Need prove both SRAM regions simultaneously accessible
and non-aliasing on cold entry, then validate exact physical MMIO and DRAM
aperture policy, DSU prelude and UART/fault reporting. No raw binary emitted.

Reproduce after importing the original V36 archive using
tools/import-v36-high.py (skip reimport if already imported):
    sh tools/check-ddr1848-native.sh

The checked-in driver reproduces the local compiler/link/model procedure;
the repository wrapper itself was not run in a full Git checkout here.
No USB, no storage writes, no changes to fixed-528 firmware.

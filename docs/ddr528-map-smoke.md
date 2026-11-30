# Fixed-board map and first DDR scratch experiment
## Hardware evidence
Board capture 20261130-023904 contains both original firmware and the
independent SRAM experiment. Original reports stride=2, config=0,
channel hashes 20/40, bank hashes a00/1400/2800/0, rank hash 0,
four single-rank 16-bit 1GiB channels and the low DRAM bank starting
at 00200000. Independent second pass rc=0, readback faults=0,
post CA/mode8 mask=f; MR5/8/12/14 = 01/12/5c/5c before and after
mode8 for every channel. No DDR address access in that capture.
## Mapping evidence
Re-executed bb34 from the original v1.18 binary using the restricted
AArch64 interpreter: 184 steps, rc=0, stub UART print only.
Input observed geometry and derived table index 0, four channel IDs
0..3, type8, table 116c0 and selector 2. Writes in order:
FD586300=2021, FD587240=2021, FD586314=20, FD586318=40,
FD586304=a00, FD586308=1400, FD58630c=2800, FD586310=0,
FD58631c=0; read primary and mirror 304..31c into 244..25c;
FD59E010=01f00000, FD59800C=001f0000. Primary and mirror
candidate values agree with original UART stride/hash. No actual
system-map MMIO readbacks yet. Exact comparisons deliberately stop
on unanticipated readbacks. Sideband lower masked bits expected zero
under Rockchip hiword semantics, not yet tested on this board.
## Scope
Optional DDR528_MAP_SMOKE flag, plus existing cold signature, only
after same-run post CA/mode8 and renewed controller status checks.
No full original final training claim; no final voltage training,
frequency switching, system OS_REG publication, or DDR execution.
Experimental map and 4 KiB destructive scratch at 02000000..02000fff
only. Entire SRAM code, stack and vectors remain in SRAM; MMU/D-cache
disabled. Map mismatch prevents any scratch access. Complementary
first-word test then three full-block pattern passes. A hardware
bus hang can still stall even with barriers and exception vectors.
Do not run with OS or valuable live DRAM data. No eMMC/NAND writes.
## Actual offline tests
- map528 native: 18 ordered writes, 20 readback failures, 2 input
  rejects, 4KiB smoke plus address alias and corruption tests PASS.
- Prior planner and second-pass regressions PASS (1159 input faults,
  40 stage/channel faults + 4 input rejections); post-second
  orchestration PASS with 64 injected failures.
- Clang/LLD AArch64 locked 31316, signed diagnostic 34724, signed
  map/smoke 35764 bytes; all no relocations. Signed map/smoke zero
  BSS and 4096-byte stack. Main static stack use 1360, map publisher
  640; not exhaustive stack proof. Local files reconstructed from
  repository and new source blob hashes checked. GNU build not tested
  locally.
## Board experiment
Fresh power cycle, pure CODE471 SRAM monitor, timerinit, usbstart.
Build ddr-second-live.mk with existing signature plus
-DDDR528_MR14_DIAG -DDDR528_MAP_SMOKE, then sram-usb run as before.
Expected [MAP] rc=0 step=7 and [RAM] rc=0 step=5, terminal
4KiB DDR SCRATCH PASS. This is only limited RAM function evidence.
Stop and cold reboot on failure; report final lines (default stage
trace). Never treat 4KiB success as full 4GiB or final training.

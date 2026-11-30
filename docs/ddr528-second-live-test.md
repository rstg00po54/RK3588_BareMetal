# Fixed 528 MHz second-pass experiment

Scope is the observed four-channel, single-rank LPDDR4X board (MR8=0x12,
row16, col10, width category1), no general DDR support.

## Evidence and verification
- The new independent offline instruction interpreter
  tools/ddr-v118-second-trace.js executes original v1.18 machine words.
  First isolated path matches previous baseline: 641/497/436/313 steps,
  68/32/43 controller/electrical/PHY accesses. With observed geometry,
  fixed-528 mode1 regeneration/CTL/electrical/PHY: 570/497/436/310
  steps, 66/32/43 accesses. Scripted commit ACKs, not silicon.
- Isolated mode1 differences: omit initial C+280 bit29 write, MSTR
  01080002, PHY+4 clear bits29:28 (tested seed 0, all ones, 789606c0).
  89dc's mode argument is loaded from stack at 8bc8,8e18,8e68,9030:
  controller, PHY timing, print, extra MR14 before MR22 respectively.
- Native C test of second528.c + real lower-level C implementations:
  four-channel ordered mock success, 776 writes, 482 reads;
  40 injected stage/channel failures + 4 input rejections PASS.
  Native planner regression: 1159 rejected inputs PASS.
- The local sources used for the live image were reconstructed from
  repository contents and verified by Git blob SHA, not a fresh clone.
  Clang AArch64 + LLD build with the actual cold signature and MR14
  diagnostics: 32420 bytes. Default locked image: 30100 bytes.
  Both ELF files have no relocations, zero-size BSS, 4096-byte
  reserved stack. Clang stack usage: live_main 1216 bytes, second528
  656 bytes, planner 128 bytes, individual lower helpers 128 or less
  on second-pass path (not an exhaustive dynamic stack proof).
  Locked main disassembly shows no call to probe or second pass.
  GNU toolchain not present in local environment; GNU build untested.
- The signed build is for an explicit fresh cold power cycle only.
  It reruns first probe and accepts second pass only if all four
  channels match the observed geometry. Readback checks MSTR rank,
  STAT, two controller map words, DFISTAT, PHY mode bits and PHYREADY.
  No global channel map writes, final training or DRAM address accesses.

## Board test
Build from the ddr528-live-probe branch, using the previously reviewed
/tmp/rk3588-ddr528-cold.h:
    make -f boot/ddr-second-live.mk -j$(nproc) LIVE_CPPFLAGS='-DDDR528_COLD_SIGNATURE=\"/tmp/rk3588-ddr528-cold.h\" -DDDR528_MR14_DIAG'
Power off fully, load pure SRAM monitor through CODE471, timerinit,
usbstart, then:
    sudo sram-usb run out/sram-ddr-second-live/ddr528-second-live.bin
Look for second rc=0, second stage=0x11, second channel=4,
second readback faults=0. Compact trace 0x200+stage marks second pass.
USB stops as in prior experiment. Do not repeat on partially configured
hardware. A cold signature is not independent proof of POR.

The whole 89dc second pass has not been differentially emulated in
one continuous original-instruction run. The C sequence reuses
physically tested first-pass ordering with decoded differences.
The vendor unpatched second frequency is 1848, deliberately not used;
the residual vendor baseline timing differences are not yet explained.
An MMIO transaction can hang despite bounded polling. Real hardware
test is required now, before final training, global mapping, or RAM
access. No changes to main.

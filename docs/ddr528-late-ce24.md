# 528 MHz late-state comparison and isolated ce24 diagnostic

Board captures 20261130-060354 (vendor FSP1) and 20261130-060817
(independent FSP0) have 526 BUS addresses each: 504 common MMIO
addresses, 388 equal, 116 differing; six common DDR addresses return
FFFFFFFF on vendor and ABORT on independent. Sixteen bank-relative
addresses per log differ in address. No DDR pattern test in either run.

Actual LLVM AArch64 disassembly of GitHub blob 8d5e55ebf63d94618b448b79757b1f07733fd076
at ce24..cecc and cf38..cfe4 resolves the ten CRU writes and two
writes per active channel. cf38 identifies H+88=FD7C0000, H+8+ch*20
as PHY, H+c8/d0 as DDR GRF. ce24 uses H+d8..e4 channel IDs,
skipping 15. The tested board has four channels.
The predicted CRU, PHY+18 bit12 and GRF+1c low nibble results match
the measured differences. This is a hypothesis for the external abort,
not evidence of the cause. The vendor calls ce24 at b92c, but its
complete preceding context and dependencies are not yet reconstructed.

post528_late is a deliberately separate, opt-in experiment, after
successful independent map publication and baseline abort.
It accepts only the exact measured pre-state (including F0, four
channels, controller/DFI/port status), checks all inputs before writing,
replays original ten CRU hiword writes and eight per-channel writes,
checks readback and stops on mismatch. Additional software readbacks
are diagnostic, not part of the original ordering. No permission
changes, DDR stores, USB restart, or storage writes.
No GRF latency or other candidates in the same experiment.
Native isolated mock test and AArch64 object compilation passed locally.
Full linked image, actual MMIO effects and silicon results remain untested.
Mock implements hiword semantics, not a real DDR state machine.

Host test:
    cc -std=c11 -O2 -Wall -Wextra -Werror boot/ddr_cold/post528_late.c boot/ddr_cold/test_post528_late.c -o /tmp/test-post528-late
    /tmp/test-post528-late

Only after full review/build, use the existing reviewed cold signature,
fresh physical POR, pure SRAM monitor, timerinit, usbstart, and RAM-only
sram-usb run. Opt-in define DDR528_LATE_DIAG alongside existing
DDR528_COLD_SIGNATURE and DDR528_MR14_DIAG. Baseline BUS snapshot
must show abort before the helper is entered. Report the entire UART
log. A bus access may hang despite synchronous exception recovery.
Never retry on partial state. Never flash.

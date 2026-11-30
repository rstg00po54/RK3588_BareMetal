# Continuous original v1.18 fixed-528 trace to first DDR store

Offline only. No target MMIO, no hardware test, no storage writes.
Original blob SHA1 26e6d5213061dde0d8cb9aceb322c4706b864365.

## Actual main and frequency distinction

Start at original outer function 992c, with original embedded
global pointers and parameters (no synthetic replacement H/R/P/T):
H=ff016a08, R=ff016b10, P=ff016950, T=ff015f88.
Original cf38 and 6dc4 run inside the main flow.
H+e8..100 = [0,13,1,1,0,0,0] in the scripted cold case.
First 89dc uses 528 MHz. Unmodified blob selects 1848 MHz before
the second 89dc; this explains the reached 3af4 training branch.
Do not infer that high-frequency branch is required at 528.
Actual aa68 argument x4=x5=0, x3=1 for rank0 single rank case.

The documented Rockchip parameter table has start tag at 115d0,
version 5. Using the ddrbin_tool.py index/field definitions and
the same three settings as pack-ddr528-reference.sh:
  file offset 11658: 00210738 -> 00210210 (lp4x_freq=528)
  file offset 11618: 00005100 -> 00005110 (dfs_disable=1, boot_fsp=0)
Patch applied only inside offline interpreter memory, original
instructions unchanged. This is not a generated hardware image.

Continuous main execution:
  9e24  first 89dc before: steps 905, writes 2, T[0]=528
  a8b8  second 89dc before: steps 20414, writes 1842, T[0]=528
  aa04  first combined training: steps 30909, writes 2618
  aa68  first 3af4 call: steps 32673, writes 2856
  aa04 / aa68 repeat for channels 1,2,3
  ab40  50bc before: steps 40745, writes 3586
  ab44  50bc after: steps 43748, writes 3704
  ac20  before first low-address DDR store: steps 43768,
        MMIO reads 2616, writes 3704
Four channels after geometry detection:
  [1,10,3,1,1,0,16,0,0,0,16,0] matches board log.
Original 3af4 early return is taken at fixed 528; no extra high
frequency training is required on this observed path.
The exact original 50bc 118-write trace from continuous main
includes scheduler CH0 FE000010=4f120a10, +14=0b030708,
+18=00000c04, +20=00001111, +24=0000002c, +1c=0000033c.
Same six values for all four channels.
B+604=4a, B+38=160098, GRF+18=ffff0004,
PHY+e04=80000000, C+180=200 then 210.
These agree with isolated helper outputs under the given model.
First DDR store instruction ac20 would write 1 at address zero.
No DDR store is executed by --main-528 (stops BEFORE ac20).
A separate exploratory sparse-memory run observed 32 walking-bit
writes/reads at low addresses, then stopped at attempted
address 0x200000000. High address test and subsequent late
initialization are not yet modeled; never replay these addresses
on hardware from this note.

## Scheduler recovery
Original c6ec type8 fixed divisor2 path: timing pointer from
R+230, parameter pointer from R+228, table via 3228; channel
record bytes at R+ch*6c+3c..53. Six MMIO stores c980..c9ac.
Native post528_scheduler.c preserves bitfield and unsigned wrap
semantics; only type8, not all DRAM types.
8 original vectors (param40 0/1, zero or nonzero descriptor
bytes, generated or synthetic timing values) were executed in
original interpreter, all 6 address/value writes matched native
GCC test; repeated for four channel address offsets (32 cases).
AArch64 clang object build also passed. Git blob hashes:
  e90117785d8668db8ba2afd6df836f3337372ddd post528_scheduler.c
  29075c19744d27fceca610a54c0c5d304e03d3da post528_scheduler.h
  804c5b1c2f9828fd7fa25a2cf17a8d7db2c4b621 test_post528_scheduler.c
The module is not linked to the live firmware.

## Reproduce
    node tools/ddr-v118-second-trace.js reference/rkbin/bin/rk35/rk3588_ddr_lp4_1848MHz_lp5_2400MHz_v1.18.bin --main-528
    cc -std=c11 -O2 -Wall -Wextra -Werror boot/ddr_cold/post528_scheduler.c boot/ddr_cold/test_post528_scheduler.c -o /tmp/test-sch
    /tmp/test-sch

The original main uses scripted PHY/DFI/MRR/PLL acknowledgements,
zero-default MMIO, logging buffer and stubbed timer/print routines.
It is not an electrical or cycle-accurate simulator. Main trace
has actually been executed to ac20 with the same three parameter
fields, but the entire C cold path has not been compared against
it. The 3704 MMIO writes are one reference path, not a full
driver or proof of DRAM correctness.
Next: recover full fixed-board 50bc orchestration, derive
continuous native trace with matched seeds/inputs, compare all
operations up to ac20, then original post-memory-test finalization
and complete firmware build. No new board test requested.

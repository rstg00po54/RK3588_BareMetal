# DDR528 observed geometry and second-pass plan
The user supplied a successful real probe log (2026-11-30, 013122):
first stage=17, probe stage=12, rc=0, candidate mask=15. All four
channels report MR8=0x12, one rank, g[6]=16, g[7]=0, g[10]=16,
CA passing=0x55500, selected=10, DFI=17. Mode8 periods are
513,510,508,504. The serial capture contains duplicated/misaligned
text; the later result summary confirms the values. This is not
proof of addressable DRAM. Earlier vendor loader reported 4 GiB.

## Exact scoped map derivation
Original v1.18 words at 8cb4..8cd8:
29430002 b8636a81 6b00005f b941b682 1a9f07e0 7100043f
1a9f17e1 7100245f 2a010000 54002781.
LLVM disassembly confirms asymmetric rows OR single rank. Non-type9
branch 91c8 XORs this bit with 1, then shifts left 2, hence index 0.
Table 11490 is 10 words. 8d7c starts the row-disable loop at 18,
not 17; 91d4..9200 applies shifts 24 and 16 to A+1c for row0=16.
8d90..8da4 ORs 0x3f into A+4 when rank count=1.

The candidate controller values are A+4=3f3f3f3f, A+1c=1f1f0707,
and the other words in second528_plan.c. bb34..bd84 for four equal
channels and map index 0 yields the eight system-map words
2021,a00,1400,2800,0,20,40,0, plus mirrors. This is a prediction
from the original instruction path, NOT live register readback.

## Test and status
Local native C compilation with -std=c11 -O2 -Wall -Wextra -Werror:
second528 plan: observed four-channel geometry PASS
second528 plan: 1159 rejected inputs PASS; NO MMIO
AArch64 freestanding clang compilation of planner object also passed;
linking/integration has not been done (object calls memcpy/memset).
Run native test from repository root:
    cc -std=c11 -O2 -Wall -Wextra -Werror boot/ddr_cold/second528_plan.c boot/ddr_cold/test_second528_plan.c -o /tmp/second528-plan-test
    /tmp/second528-plan-test

## Still locked
The planner does not write hardware. MSTR 01080002 is the existing
mode1 controller candidate; MR14=5c is from first-pass timing bank,
not yet verified for second-pass timing generation. Do not replay
the plan on silicon until 6dc4/5e38 mode1, 32a0/6214 mode-dependent
parameters, MR command ordering, final training, channel-map call
ordering, and address-space routing are verified. In particular
the source notes still have unresolved refresh timing values and
post-training saved-state pointer roles. No DRAM test yet. No
target operations requested by this offline change.

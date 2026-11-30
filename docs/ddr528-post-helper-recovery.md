# 2748 / cb78 offline recovery

Original v1.18 SHA1 26e6d5213061dde0d8cb9aceb322c4706b864365.
Original 50bc trace annotated with executing store PCs:
- 2dd8 MRR: 16 writes across four channels.
- 512c/5134 geometry metadata; 519c/51bc..51cc/5274 map/scheduler.
- c980..c9ac scheduler timings (c6ec).
- 289c..28e0 and 2738: refresh update/commit.
- 52b4 C+100=1 before cb78.
- cbd0/cbe4/cc04/cc0c/cc18/cc2c/cc9c/cc7c: cb78.
The 50bc path is isolated and synthetic, not the full main execution.

2748 uses dec rank density; for fixed single rank, col10, bank3,
G+0c=G+10=1, row14..18 correspond to 256..4096 MiB.
For type8, bank0, original uses the following ns constants:
density MiB / short / alternate / long
256 / 60 / 60 / 130
512 / 90 / 90 / 180
1024 / 90 / 140 / 280
2048+ / 90 / 190 / 380
C+200 bit8 selects alternate vs long for B+604.
Convert to cycles with ceil(ns * MHz / 1000).
B+38 uses floor(((long+7)*MHz+floor(MHz/2)+999)/1000),
minimum 2. B+608 field uses short. Preserve OR semantics.
At 528 MHz row16 bit8=1: 74, 152, 48 cycles.
At row17 bit8=0: 201, 205, 48 cycles, matching the old first-probe
profile constants c9/cd/30. This numerical agreement does not prove
which geometry/flags the vendor main uses at each stage.

cb78 calls b98c then writes GRF+18, +4, +24, +130 (odd channel +4).
C+100.bit0 determines 2fff2fff vs 2fff2000. Sets PHY+e04.bit31.
cc1c tests a 64-bit load from H+e8, encompassing BOTH e8/ec words.
Then C+180 bit9 is set if either word nonzero; bits7:4 and 3:0
are selected separately using ec/e8 and rank count. Single-rank
case implemented, two-rank not included. No guess about flag meanings.

Actual offline verification: original machine instructions executed
on 20 refresh inputs (row14..18, bit8 clear/set, 528/800 MHz) and
8 cb78 flag inputs (e8=0/1, ec=0/13, C+100.bit0=0/1).
Native GCC compiled the recovered C with the original posttrain
formula, tested address, value, order of EVERY write against
captured original traces (not just hashes). All 28 vectors PASS,
plus timeout and argument guards. Native source files sha1:
fc33801dfb20baedc5a860b1ecffa1e94a2b9701 post528_recovered.c
0dc38469bf77044e96744ce6e9359a9c27acb422 post528_recovered.h
87d2ea78207b55fdd2baa8b0bd4c5817006e23 test_post528_recovered.c
AArch64 clang freestanding compilation PASS, object 2168 bytes.
The object is NOT linked to the live image. No hardware tests.

Run offline:
    cc -std=c11 -O2 -Wall -Wextra -Werror boot/ddr_cold/post528_recovered.c boot/ddr_cold/posttrain.c boot/ddr_cold/test_post528_recovered.c -o /tmp/test-post528-recovered
    /tmp/test-post528-recovered

Interpreter analyze(blob,{post50bc:true,trainedDfi:true,helper:
{type:"refresh",row:16,flag:1,freq:528}}) or helper
{type:"cb",e8:0,ec:13,enabled:1} returns original write pairs.
Actual raw flags at main call site and c6ec scheduler math still
need reconstruction; then compare full 50bc and 89dc. Do not
replay synthetic registers on silicon. No live build changes.

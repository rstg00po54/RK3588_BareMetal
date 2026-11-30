# Original fixed-528 main return / 50bc orchestration checkpoint

Original SHA1 26e6d5213061dde0d8cb9aceb322c4706b864365.
Offline only, no hardware access. Continuous original instruction execution
uses the same original parameter table change as --main-528. The new
--main-complete option enables bounded ideal sparse memory for test windows
at 0, 8, 16, 24 GiB (each limited to 256 MiB, 64 KiB stored bytes cap).
These are temporary test windows, not final contiguous 4 GiB addresses.
Never use the model's window addresses for live memory stores.

Actual original execution with mainComplete:
142309 instructions (includes interpreted/stubbed routine dispatch),
10226 MMIO reads, 7640 MMIO writes, 974 ideal-memory reads, 944
ideal-memory writes, return x0=0. Four temporary windows reached.
DFI, MR, PLL and PHY training completion still scripted; hiword register
write semantics are not comprehensively modeled. A successful return in
this model does not validate silicon, electrical training, or real aliases.
Trace before ac20: 3704 writes. After first store: 3936 additional MMIO
writes. b92c ce24 entry after 7622 writes; b930 return after 7640.
Full 7640-write original sequence is reproducible, not a full native match.

50bc exact fixed-board path:
16 MRR command writes (rank0 MR8 on four channels);
2 FD588088/8c metadata writes;
100 per-channel scheduler, geometry, refresh, GRF/PHY writes.
CH0/1 each 26, CH2/3 each 24.
All original 118 address/value pairs from continuous main ab40..ab44
were copied to the local comparison environment and compared with actual
GCC native trace, 118/118 exact sequence equality. Input geometry reject
guard also tested. Clang AArch64 freestanding object build passed (2408 B).
Source Git blob hashes (local matches remote):
post528_50bc.c b5db0d7983e7258716a347c6643ea41eaf63449a
post528_50bc.h 9eb658723dc801faa7a70de7235b55cb974a82ec
test_post528_50bc.c 1519dedd80f25dc1a7f141d35032208adbcd3b21
post528_recovered.c 05dca1f8be22a85980b39f6f8052519a770decd9
post528_scheduler.c e90117785d8668db8ba2afd6df836f3337372ddd
posttrain.c c91d6cb06165babc947366d3b204841d5e1c8047
dfi_fragments.c 29c696fa5fa7e214794de90b8cc560c2bff866ba
Fixed geometry metadata and timing inputs are specific to this board;
helper does not implement arbitrary geometry. Extra preflight reads and
bounded polls differ from original. No live link, no target writes.

Reproduction:
    node tools/ddr-v118-second-trace.js reference/rkbin/bin/rk35/rk3588_ddr_lp4_1848MHz_lp5_2400MHz_v1.18.bin --main-528 --main-complete
    node tools/ddr-v118-50bc-compare.js

The new Node compare runner has not been invoked end-to-end in one
checkout/runtime; separate original and local C runs were compared
exactly. Next priorities: partition the 3936 post-store writes by
function, restore original temporary map/test/finalization logic,
reconstruct continuous native pre-store sequence including all
geometry detection and PHY post steps. No new board test yet.

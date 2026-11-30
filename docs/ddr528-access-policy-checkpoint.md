# Stage-specific access policy and locked physical preflight

Offline build/test checkpoint. No target execution or physical bus I/O
was performed in this checkpoint. Existing live DDR diagnostics and
the earlier physical-preflight document are unchanged.

Two actual complete native runs were instrumented at read and write
callback entry. Union contains 953 unique aligned MMIO addresses,
2868 distinct slot/direction/address permissions, compressed into
542 disjoint contiguous spans. Read/write masks are distinct.
The 14 slots are clear, probe, second, train CH0..3, post50,
walk, late CH0..3, final. Invalid or repeated transition latches
rejected. Slot 9 permits no MMIO; memory policy only recognizes
aligned words within the first 64 bytes of the four temporary
windows. This is NOT physical memory authorization. Policy is
address/direction/stage-based, not a proof of register write-value
legality or coverage of unseen silicon-specific branches.

Native guarded tests run both full paths, each 7692 writes,
same byte-for-byte output as previous native flow:
model0 FNV1a32 4441b9bf, model1 e99fb26f.
14 gate rejection injections pass. Negative tests for invalid
transition, wrong direction, wrong channel, alignment, oversized
address, DSU policy address and DDR window bounds pass.
AArch64 policy object text+rodata 6920 bytes.

Separate locked preflight entry derived from v02 entry removes
early UART output and physical store probe entirely. Uses EL3 vector
table and synchronous abort recovery only at probe load instruction.
Rejects incorrect EL, MMU/cache enabled, or CNTFRQ != 24MHz.
Uses exact limited preflight read set of existing cold528_snapshot.
No physical MMIO/DDR write callback, no DSU/firewall modification,
no transition to main528_flow. Even a passing snapshot stops.
A synchronous load abort can be caught; a stalled bus need not
generate such an abort. The snapshot is not proof of a fresh power
cycle. SRAM status must be retrieved by an external mechanism;
no UART or USB reporting path supplied here.

Actual clean staged build:
    make -f boot/ddr528-access.mk -j8 check
    python3 tools/ddr528-access-audit.py
Both completed locally. The audit regenerates the exact table
in memory and compares; --write is explicit and changes the table.
Review new addresses, never blindly treat generation as authorization.

Preflight binary padded size 9716 bytes, original unpadded 9713.
SHA256 048db7f2068f75f5a2e7d4c7697c7c807ebbf8c7e7d236df1aaa67a5387b200d.
No unresolved symbols or ELF relocations. Own stack frames:
boot_main 64, cold528_snapshot 112, rd 32 bytes.
Status offset in this build 0x15a8, address 0x15e8.
Status 528e0001 running, 528e0000 snapshot accepted, 528e0002
snapshot rejected, 528e00fb system state rejected, 528e00fc
load abort, 528e00fd address rejected, 528e00fe fatal exception.
Do not assume these offsets across builds. No target run.

All added source/table/build file Git blob hashes checked against
locally compiled/tested files. The old 59556-byte SRAM dry image
is still separate; new policy object and physical preflight image
are not linked into it. Remaining: physical guarded MMIO backend,
timer and terminal failure handling, exact cold signature, actual
temporary-window access provenance, real handoff payloads, then
physical full-image link. Previous 52 extra writes and unresolved
AFC/B4 branch remain open. No new board test requested.

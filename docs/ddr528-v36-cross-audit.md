# Recovery V36 cross-audit (user-supplied archive, 2026-12-01)

V36 is cumulative V35, narrow synthetic 528->1848 LP4/4X core and
separate SRAM-only selftest. Not a physical DDR release. No need to
replace the working SRAM monitor or boot a second SRAM selftest.

Re-executed archive test_bf80.py: 256 record comparisons, 768 ordered
MMIO events, 255/474 original BF80 instruction addresses, 5 rejected
records. Re-executed test_adjust_native.py: 384 cases, 56 sample rejects,
50704 ordered events. These use scripted MMIO, not physical PHY.

Imported/adapted unified/src/ddr_record.c as post528_record.c:
narrow type8 single-rank four equal 1 GiB geometry, primary/mirror
0x2021, caller-supplied BF80 header flag. Pure 180-byte tag payload
(the original 184-byte buffer includes a trailing hash slot).
No physical access, no automatic publication, no permission to use
reported memory. Flag1 reports 0..0xf0000000 and high segment
0x1f0000000 length 0x10000000. Flag0 reports only low segment.
Native test checks the actual fixed-528 original ATAG hash ded32643,
both flags, guard bytes and 8 invalid inputs. Executed actual V36
BF80 instruction interpreter against adapted C via ctypes for 128
single-rank inputs (both flags): every 180-byte payload matched.
AArch64 module compile PASS; Git blobs matched local tested sources.
Run make -f boot/ddr528-physical.mk check-record (target added;
equivalent direct GCC command was executed locally). Not linked
into physical firmware; other ATAG payloads still missing.

Critical differences:
- V36 unified/src/training_math.c uses the same half-period offset
  as our reference. No resolution for third low-frequency MODE8.
- V36 unified/src/probe.c still has unconditional extra first
  MODE8 pulse. Original fixed 528 path skips it (previous audit).
- V36 sram_model_cold unconditionally calls main_platform_handshake
  (CED0), whereas original binary 9a2c..9a54:
  ldr x0,[x19]; add x0,x0,#0x10,lsl #12;
  ldr w0,[x0,#0x14]; tst x0,#7; b.eq 9a54;
  ... bl ced0 at 9a50.
  Fresh-board cold signature has STAT&7==0, so no CED0 here.
  Original interpreter confirmed no CED0 invocation in fixed-528
  complete run (second callsite ac8c also skipped). Do not import
  unconditional CED0 or widen hardware allowlists.
- V36 main_second_lp4 specifically requires 1848 and uses high
  training dispatcher. It is not a drop-in substitute for fixed 528.
- V36 high-frequency/DFS, parameter generation, record adapters
  useful for future integration. Original main and late scan scope
  still incomplete; do not treat smoke tests as full equivalence.

No physical changes, no new board test requested. Preserve existing
baseline and offline vendor trace work; next compare full 528
write/read trajectories, then port high-frequency modules separately.

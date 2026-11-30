# Integrated fixed-528 SRAM mock build

This is a dry-run binary, not a DDR loader. All memory and MMIO
operations use SRAM-resident mock state. No target bus access or DDR
permission changes. Do not use it to initialize physical memory.

The callback-only main528_flow module integrates clear, probe, second
pass, four post-second training calls and AFC/B4 updates, 50bc, walking
test, four late channel scans, and final mapping/handoff callbacks.
Phase gate rejects before phase I/O; failure stops the sequence.
The original live diagnostic makefile and entry remain unchanged.

Actual clean staged build from locally recovered source files:
    make -f boot/ddr528-dry.mk -j8 check
Clang 17.0.0 target aarch64-none-elf, LLD 17.0.0, native GCC host
test. Final padded image: 59556 bytes, 5980 bytes below 64KiB.
ELF sections: text 0x893c, rodata 0x874, data 0x60, bss 0x4690,
stack 0x1001 (including one marker byte). Stack top 0xe8a0,
image end 0xe8a1. No undefined symbols or ELF relocations.
Binary SHA256 521fdb6eb06a878535546dad72f2bbe4b7cea497136c1e8cc4207bd14d6268e7
for this exact toolchain and build. Status symbol at 0x9210 in
this build: 528d0001 running, 528d0000 success, 528d00ff failed
assertion, 528d00fe exception. No execution of the target ELF
has been performed. Native execution is not target execution.

Host tests:
  model 0 writes 7692 hash 4441b9bf gates 14 regs 809
  model 1 writes 7692 hash e99fb26f gates 14 regs 809
  14 gate fault injections PASS
Both complete native output streams compared byte for byte to
the preceding continuous native test logs. Gate failures checked
for precise preceding write count, no later stage or publish.
The 52 extra writes described in continuous-native-checkpoint
are still present. Placeholder handoff buffers and explicitly
seeded final readback state are still present. This validates
software composition, not physical behavior.

Uploaded Git blob hashes checked against local tested source:
 main528_flow.h 0a8f46a60534d830d40488bbd2d36b1e79517ac6
 main528_flow.c 581e3a5c9837071be4f0af6fd7055c1fa450b2e6
 main528_dry_entry.S b7ebbae040c93e4e0ac79022260495d5cc7346d7
 test_main528_flow.c e45d66b1e57180578e0a99ac4afc47d3462113fc
 boot/ddr528-dry.mk 5980b823f6948b4b74625b59a050fb96649ad7c3

Remaining: physical backend with stage-specific access allowlists,
cold provenance and real timer/barrier/abort semantics, resolution
of temporary windows and actual handoff payloads, verification of
AFC/B4 and additional pulse branch on proper state, full linked
physical build and separate stack audit. No board test requested.

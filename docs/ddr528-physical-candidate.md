# Fixed-board physical 528 MHz candidate

First integrated physical diagnostic, not a bootloader, not a validated DDR
driver. No flash writes, security policy modifications, ATAG publication,
or DDR code execution. Existing diagnostics remain unchanged.

Build without a reviewed cold signature is locked before the DDR MMIO
write path. UART logging uses the existing SRAM-shell UART only, without
configuration writes. Compile with the board's previously reviewed
DDR528_COLD_SIGNATURE; never substitute a fabricated zero signature.
Fresh full power cycle is still required, since register equality alone
does not prove cold provenance. With a signature but without
DDR528_ALLOW_TEMP_WALK, flow stops after 50bc before any temporary-window
memory access, status 528f0002. With both enabled, first read all 64
temporary-window words (0,8,16,24 GiB; 64 bytes/window), then run the
original walking test and subsequent training. These are temporary
mapping windows, not the final 4GiB physical range. Readability alone
does not prove a safe or nonaliased mapping. Only use on isolated cold
bare-metal test hardware, never a running OS or vendor-loaded DDR.
No permission workaround: if the bus aborts or a register guard fails,
stop, report, and cold reset. A stalled bus or asynchronous exception
may prevent reporting. Synchronous probe loads/stores have dedicated
EL3 recovery; other exceptions halt and record ESR/ELR/FAR in SRAM.
The physical backend uses the actual CNTPCT at 24MHz, bounded polling,
DSB after stores and the existing stage/direction/address policy.

Final map and CE24 use the verified modules. Handoff callbacks explicitly
omit real publication; they do not write dummy data to DDR. After success,
read-test access to the isolated 02000000..02000fff scratch and three
write/read patterns. Destructive test; 4KiB only, not full capacity or
proof of all-channel independence. A 4KiB pass is not full DDR validation.

Actual local builds with Clang/LLD 17:
- default locked build linked.
- full path including conditional walk and scratch code linked using a
  compile-only dummy header (not a hardware signature, not uploaded).
  Padded image 50532 bytes, 15004 bytes below the 65536 limit,
  including 4096-byte stack. No undefined symbols or relocations.
  .text 0x8c1c, .rodata 0x2314, .data 0x80, .bss 0x5b0.
  Largest own stack frame 656 bytes; runtime stack high-water not measured.
- Existing guarded host flow: both models 7692 writes, 14 gate faults,
  address-policy negative tests PASS. Physical backend not executed
  on target. Known 52 additional native writes remain, AFC/B4 branch
  provenance remains open, whitelist may reject unseen real paths.

Build on the test host with its real reviewed signature:
    make -f boot/ddr528-physical.mk -j8 LIVE_CPPFLAGS='-DDDR528_COLD_SIGNATURE=\"/tmp/rk3588-ddr528-cold.h\" -DDDR528_ALLOW_TEMP_WALK'
Use only the existing SRAM monitor RAM upload/run mechanism, never flash.
Do not test with the dummy header used for offline linking.

Status codes:
528f0000 flow and 4KiB scratch pass
528f0002 intentional stop before temporary walk (not success)
528f00f4 flow rejected/timeout, stage and substage printed
528f00f5 signature mismatch
528f00f6 no reviewed signature
528f00f7 cold guard rejected
528f00f8 unsafe CPU state
528f00f9 scratch pattern mismatch
528f00fa timer stalled
528f00fb store abort
528f00fc load abort
528f00fd policy rejection
528f00fe unexpected exception (SRAM status only)
First hardware run should record UART from SRAM entry, last stage/address
and return code, then power-cycle. Do not retry a partial initialization
without a full cold reset.

Git blob hashes checked against actual locally compiled source:
 main528_physical.c 6c67e1425fbd915bebc8d0ea30353ceb147260bf
 main528_physical_entry.S 2f75c18d3b768eec0b6fced95e85c399c47701c4
 boot/ddr528-physical.mk 237d424010b25e99f91caa0edd0a5ca49bfe5600

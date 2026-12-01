# DDR1848 SRAM layout preflight

Original v1.18 LP4_1848/LP5_2400 blob
8d5e55ebf63d94618b448b79757b1f07733fd076 is 75320 bytes (0x12638).
At offset 0x0c the entry loads the address literal at 0x38, equal to
0xff001000. It reads its own PC via BL at 0x10 and compares the
256-byte aligned address. On success 0x34 branches to 0x10530.
It pushes registers on the existing SP; no initial SP assignment in
this entry. Exact ROM-provided SP is not established.

If loaded contiguously, original image range is 0xff001000 through
0xff013637 inclusive. The 64 KiB limit in physical528-link.ld and
pack-ddr528-direct.py is a local validated policy, not a demonstrated
physical SRAM ceiling. Preserve that limit; no enlarged USB transfer
required for a split code/state layout.

This independent SRAM-only diagnostic uses the previous direct UART2
setup, EL3/MMU/cache guard, fault vectors and bounded UART polling.
Six locations at matching offsets across two slots are saved, written
with distinct values simultaneously, read back, restored in reverse,
and verified. It does not touch DDR registers or DRAM or write storage.
The active image and stack end before the first test word. This is a
sparse check, not a proof of all bytes or all bus transactions; a bus
hang is possible. Fresh cold boot only. Power-cycle after each test.

Build from repository root with the same GNU cross toolchain as the
fixed-528 project (aarch64-linux-gnu-gcc, ld, objcopy). CROSS_COMPILE
may override the prefix; no Clang/LLD required for this probe:
    sh tools/build-ddr1848-sram-probe.sh

Enter MaskROM with a cold power cycle; open existing UART terminal
before sending:
    sudo rkdeveloptool db out/ddr1848-sram-probe/rk3588-ddr1848-sram-probe.bin

Expected: DDR1848 SRAM PROBE V1, SAVE and WRITE addresses,
SRAM SPARSE PASS, NO DDR INIT; POWER CYCLE.
Send the complete UART log on failure. Do not retry without power
cycling. No ul/wl/erase or other storage commands.

Historical local clang/LLD build (before switching to GCC): ELF entry 0xff001000, VBAR 0xff001800,
stack/image end 0xff003510, binary size 5392 bytes.
SHA256 ced5fbfc7953060e2e2ef647b29b771636658e5ed512961f63defdbb467f704d.
The new GNU build wrapper has not been executed with an AArch64 GCC
installation here; GNU output size/hash may differ. The real
boot_merger package has not been run here;
hardware test remains pending. Original fixed-528 build untouched.

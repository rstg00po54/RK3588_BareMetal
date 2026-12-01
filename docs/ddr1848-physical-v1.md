# First physical DDR1848 GCC candidate

SRAM sparse preflight passed on the target. This build uses the same
direct entry/EL3 vector/UART2 setup as the SRAM probe, with code in the
first 64 KiB and BSS, relocated workspace, result and 16 KiB stack in
the second 64 KiB. No enlarged CODE471 transfer. BSS is NOLOAD.
The SRAM test covered six addresses only, not every byte.

Native callbacks distinguish relocated workspace from the exact
model-derived MMIO allowlist. Cold guards check zero map, STAT and
idle plus PLL and four DSU words; DSU changes use the previous
isolated four-word sequence and are restored on normal exit and
recoverable failures. UART, timer, cold read and fixed map readback
operations are explicitly separate. Unseen MMIO fails closed.
The temporary map approval compares four OS map words against
1174 packing and the four scheduler sizes against 0x40. Only
after approval are the four temporary 64-byte DRAM apertures
accessible, and only during the walking-bit stage. The readbacks
are new hardware assumptions; if they fail, report the log, do
not disable the check without investigation.

After BB34 and CE24, the low-memory diagnostic writes and verifies
four 4 KiB regions (0x02000000, 0x04000000, 0x08000000, 0x10000000)
for three rounds. This is destructive to these RAM locations on a
fresh boot; no Flash/eMMC/USB write, no handoff or ready publication,
no vendor DDR binary execution. Geometry capacity is not measured
capacity. An unrecoverable exception or bus hang still requires a
cold power cycle; the handler cannot guarantee DSU restore on fatal
exceptions.

Build with GNU tools only:
    sh tools/build-ddr1848-physical.sh
If V36 has not already been staged, pass the existing original
archive (SHA256 24df553d287ea933e3587828c57ec5bb56285fd8ad2ca467334d4171a8e34583):
    sh tools/build-ddr1848-physical.sh /path/to/rk3588-ddr-recovery-v36.zip
No compiler installation or download is performed by the script.

Fresh MaskROM, capture UART, then:
    sudo rkdeveloptool db out/ddr1848-physical/rk3588-ddr1848-direct.bin

Expected markers: DDR1848 GCC DIRECT V1, TIMER PASS, COLD PASS, DSU PASS,
STAGE/CH/SUB, TEMP MAP READBACK PASS, BB34 MAP PASS, CE24 PASS,
LOW DDR ROUND PASS (0/1/2), DDR1848 DIAGNOSTIC COMPLETE. On failure
report the entire log and power cycle. Do not issue ul/wl/erase.

Validation: host GCC -fsyntax-only -Wall -Wextra -Werror succeeded on
the full V36/current native source set and new backend. The exact
cross GCC toolchain is not installed in the assistant environment;
GNU LTO linked size, final boot_merger output and board DDR behavior
are unverified. If link assertions fail, send the linker error;
do not relax the 64KiB CODE471 or second-slot limits.

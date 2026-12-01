# DDR1848 SRAM hardware result and MMIO access policy

User-provided direct cold SRAM probe UART log: all six SAVE and WRITE
addresses from FF006000 through FF0193CC, SRAM SPARSE PASS, restoration
verified by the probe. This supports but does not prove the split SRAM
layout. It is not a DDR test.

The new physical/access.c enumerates the exact observed MMIO addresses
and read/write directions of the four successful full-native synthetic
models, including the CE24 tail. 1197 distinct addresses, 1588
address/direction pairs. Controller, PHY, PLL and AUX groups are
compressed without losing per-channel permissions. No DRAM, UART,
DSU prelude or SRAM workspace permissions are implied. Unseen addresses,
unaligned addresses, >32-bit MMIO addresses and invalid direction
values are rejected. This is a model-derived policy, not a statement
that the values or all hardware branches are correct.

Local GNU host compilation and differential check: 1588 observed pairs
accepted, 100352 comparisons across all touched 4 KiB pages exactly
matched the traces, six invalid cases rejected. No physical DDR access
was performed.

Reproduce after V36 import:
    DDR1848_TRACE_DIR=/tmp/ddr1848-traces sh tools/check-ddr1848-native.sh
    python3 boot/ddr1848/physical/test_access.py /tmp/ddr1848-traces

The historical native audit still uses Clang for its link-only step;
the permission test uses host GCC. The actual physical DDR firmware
will use GNU AArch64 GCC, ld and objcopy. Need bind this policy into
a fault-reporting physical backend with separate restricted cold-state,
UART, SRAM and temporary-DRAM access paths. No bootable image yet.

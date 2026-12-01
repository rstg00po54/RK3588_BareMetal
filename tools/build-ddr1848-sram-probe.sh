#!/bin/sh
# Offline build only. Requires clang, ld.lld and existing rkbin boot_merger.
set -eu
cd "$(dirname "$0")/.."
D=boot/ddr1848/sram_probe
O=out/ddr1848-sram-probe
mkdir -p "$O"
"${CLANG:-clang}" -target aarch64-none-elf -c "$D/entry.S" -o "$O/entry.o"
"${CLANG:-clang}" -target aarch64-none-elf -Oz -ffreestanding -fno-builtin -mgeneral-regs-only -Wall -Wextra -Werror -c "$D/probe.c" -o "$O/probe.o"
"${LLD:-ld.lld}" --no-undefined -T "$D/probe.ld" -Map="$O/probe.map" "$O/entry.o" "$O/probe.o" -o "$O/probe.elf"
"${LLD:-ld.lld}" --oformat=binary -T "$D/probe.ld" "$O/entry.o" "$O/probe.o" -o "$O/probe.bin"
python3 tools/pack-ddr528-direct.py "$O/probe.bin" "$O/rk3588-ddr1848-sram-probe.bin"
echo "SRAM probe package built; no DDR init or persistent storage commands."

#!/bin/sh
# Offline build only. GNU AArch64 cross toolchain and rkbin boot_merger.
set -eu
cd "$(dirname "$0")/../.."
D=src/drivers/ddr/sram_probe
O=out/ddr1848-sram-probe
CROSS_COMPILE=${CROSS_COMPILE:-aarch64-linux-gnu-}
CC=${AARCH64_CC:-${CROSS_COMPILE}gcc}
LD=${AARCH64_LD:-${CROSS_COMPILE}ld}
OBJCOPY=${AARCH64_OBJCOPY:-${CROSS_COMPILE}objcopy}
for tool in "$CC" "$LD" "$OBJCOPY"; do
    command -v "$tool" >/dev/null || { echo "Missing GNU cross tool: $tool" >&2; exit 1; }
done
mkdir -p "$O"
"$CC" -c "src/loader/entry.S" -o "$O/entry.o"
"$CC" -Os -std=c11 -ffreestanding -fno-pie -fno-pic -fno-builtin -fno-stack-protector -fno-unwind-tables -fno-asynchronous-unwind-tables -mgeneral-regs-only -mstrict-align -Wall -Wextra -Werror -c "$D/probe.c" -o "$O/probe.o"
"$LD" --no-undefined --build-id=none -T "$D/probe.ld" -Map="$O/probe.map" "$O/entry.o" "$O/probe.o" -o "$O/probe.elf"
"$OBJCOPY" -O binary "$O/probe.elf" "$O/probe.bin"
python3 -c 'import pathlib,sys; p=pathlib.Path(sys.argv[1]); b=p.read_bytes(); p.write_bytes(b+bytes((-len(b))%4))' "$O/probe.bin"
python3 tools/pack-code471.py "$O/probe.bin" "$O/rk3588-ddr1848-sram-probe.bin"
echo "SRAM probe package built; no DDR init or persistent storage commands."

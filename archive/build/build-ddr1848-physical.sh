#!/bin/sh
# Build the physical DDR1848 diagnostic from tracked sources, GNU tools only.
set -eu
cd "$(dirname "$0")/../.."
D=drivers/ddr
S="$D/core"
V="$D/vendor"
case "${DDR_STAGE2:-v6}" in
 v6) O=out/ddr1848-physical; STAGE2=stage2.c; extra="" ;;
 usb) O=out/ddr1848-usb-probe; STAGE2=stage2_usb.c; extra="-DDDR_STAGE2_USB" ;;
 abi) O=out/ddr1848-entry-abi; STAGE2=stage2.c; extra="-DDDR_ENTRY_ABI" ;;
 return) O=out/ddr1848-return; STAGE2=stage2.c; extra="-DDDR_RETURN_ROM" ;;
 *) echo "Unknown DDR_STAGE2" >&2; exit 1 ;;
esac
if [ "${DDR_VERBOSE:-0}" = 1 ]; then extra="$extra -DDDR_VERBOSE"; fi
CROSS_COMPILE=${CROSS_COMPILE:-aarch64-linux-gnu-}
CC=${AARCH64_CC:-${CROSS_COMPILE}gcc}
OBJCOPY=${AARCH64_OBJCOPY:-${CROSS_COMPILE}objcopy}
for tool in "$CC" "$OBJCOPY"; do
 command -v "$tool" >/dev/null || { echo "Missing GNU cross tool: $tool" >&2; exit 1; }
done
[ -f "$S/native.c" ] && [ -f "$S/channel.c" ] || {
 echo "Missing DDR1848 sources in $S; check the repository checkout." >&2
 exit 1
}
echo "Using DDR core source: $S"
grep -q "#ifndef VENDOR1848_PREFIX" "$S/channel.c"
mkdir -p "$O"
obj=$(mktemp -d "$O/objects.XXXXXX")
trap 'rm -rf "$obj"' EXIT
flags='-Os -flto -std=c11 -ffreestanding -fno-pie -fno-pic -fno-builtin -fno-stack-protector -fno-unwind-tables -fno-asynchronous-unwind-tables -mgeneral-regs-only -mstrict-align -ffunction-sections -fdata-sections -Wall -Wextra -Werror -DVENDOR1848_PREFIX'
for f in "$S"/*.c "$V"/vendor1848_*.c "boot/startup/boot.c" "$D/physical/access.c"; do
 case "$f" in "$S"/vendor1848_*) continue;; esac
 "$CC" $flags $extra -I"$S" -I"$V" -I"$D" -I"$D/physical" -c "$f" -o "$obj/$(basename "${f%.c}").o"
done
"$CC" -Os -std=c11 -ffreestanding -fno-builtin -fno-pie -fno-pic -mgeneral-regs-only -mstrict-align -c "$D/physical/memops.c" -o "$obj/memops.o"
"$CC" $extra -DDDR1848_COMPACT_VECTORS -c "boot/startup/entry.S" -o "$obj/entry.o"
# Independent fixed-address DDR payload, built with the same GNU cross compiler.
"$CC" -Os -ffreestanding -fno-pic -fno-pie -fno-stack-protector -fno-unwind-tables -fno-asynchronous-unwind-tables -mgeneral-regs-only -c "$D/physical/$STAGE2" -o "$obj/stage2.o"
"$CC" -nostdlib -static -no-pie -Wl,--build-id=none,-T,"$D/physical/stage2.ld" "$obj/stage2.o" -o "$O/stage2.elf"
"$OBJCOPY" -O binary "$O/stage2.elf" "$O/stage2.bin"
python3 -c 'import pathlib,sys; p=pathlib.Path(sys.argv[1]); b=p.read_bytes(); b+=bytes((-len(b))%4); assert 0<len(b)<=512; p.write_bytes(b); print("STAGE2 raw bytes",len(b))' "$O/stage2.bin"
rm "$obj/stage2.o"
printf '%s\n' '.section .rodata.stage2,"a",%progbits' '.balign 4' '.global stage2_blob_start,stage2_blob_end' 'stage2_blob_start:' ".incbin \"$O/stage2.bin\"" 'stage2_blob_end:' > "$obj/stage2-blob.S"
"$CC" -c "$obj/stage2-blob.S" -o "$obj/stage2-blob.o"

# GCC driver required for its GNU LTO plugin; no system runtime or dynamic loader.
"$CC" -Os -flto -nostdlib -static -no-pie -mgeneral-regs-only -Wl,--gc-sections,--build-id=none,--no-undefined -Wl,-T,"boot/startup/physical.ld",-Map,"$O/physical.map" "$obj"/*.o -o "$O/physical.elf"
"$OBJCOPY" -O binary "$O/physical.elf" "$O/physical.bin"
python3 -c 'import pathlib,sys; p=pathlib.Path(sys.argv[1]); b=p.read_bytes(); p.write_bytes(b+bytes((-len(b))%4)); print("CODE471 raw bytes",p.stat().st_size); assert 4<=p.stat().st_size<=65536' "$O/physical.bin"
if [ "${DDR_STAGE2:-v6}" = return ]; then
 echo "ROM-return CODE471 raw image; requires separate CODE472 reference packaging."
 exit 0
fi
python3 tools/pack-code471.py "$O/physical.bin" "$O/rk3588-ddr1848-direct.bin"
echo "Compact-vector DDR1848 physical candidate; fresh MaskROM boot only; capture all UART output."

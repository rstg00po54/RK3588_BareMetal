#!/bin/sh
# RAM-only self DDR -> BootROM -> self eMMC identify CODE472.
set -eu
cd "$(dirname "$0")/../.."
DDR_STAGE2=return sh archive/build/build-ddr1848-physical.sh
O=out/ddr1848-emmc
D=src/os
E=src/drivers/storage/emmc
R=reference/rkbin
CROSS_COMPILE=${CROSS_COMPILE:-aarch64-linux-gnu-}
CC=${AARCH64_CC:-${CROSS_COMPILE}gcc}
OBJCOPY=${AARCH64_OBJCOPY:-${CROSS_COMPILE}objcopy}
mkdir -p "$O"
obj=$(mktemp -d "$O/objects.XXXXXX")
trap 'rm -rf "$obj"' EXIT
flags='-Os -std=c11 -ffreestanding -fno-builtin -fno-pie -fno-pic -fno-stack-protector -fno-unwind-tables -fno-asynchronous-unwind-tables -mgeneral-regs-only -mstrict-align -Wall -Wextra -Werror'
"$CC" -c "$D/entry.S" -o "$obj/entry.o"
for f in "$D/main.c" "$E/rk3588_emmc.c" "$E/rk3588_sdhci.c" "$E/rk3588_mmc_card.c" src/drivers/ddr/physical/memops.c; do
    "$CC" $flags -I"$E" -Isrc/include -c "$f" -o "$obj/$(basename "${f%.c}").o"
done
"$CC" -nostdlib -static -no-pie -Wl,--build-id=none,--no-undefined,-T,"$D/probe.ld",-Map,"$O/code472.map" "$obj"/*.o -o "$O/code472.elf"
"$OBJCOPY" -O binary "$O/code472.elf" "$O/code472.bin"
python3 -c 'import pathlib,sys; p=pathlib.Path(sys.argv[1]); b=p.read_bytes(); b+=bytes((-len(b))%4); p.write_bytes(b); assert 0<len(b)<=65536; print("CODE472 raw bytes",len(b))' "$O/code472.bin"
sed -e 's@^Path1=bin/rk35/rk3588_ddr_.*@Path1=../../out/ddr1848-return/physical.bin@' \
    -e 's@^Path1=bin/rk35/rk3588_usbplug_.*@Path1=../../out/ddr1848-emmc/code472.bin@' \
    -e 's@^FlashData=.*@FlashData=../../out/ddr1848-return/physical.bin@' \
    -e 's@^FlashBoot=.*@FlashBoot=../../out/ddr1848-emmc/code472.bin@' \
    -e 's@^PATH=.*@PATH=../../out/ddr1848-emmc/rk3588-emmc-probe-RAM-ONLY.bin@' \
    -e 's@^NEWIDB=true@NEWIDB=false@' \
    "$R/RKBOOT/RK3588MINIALL.ini" > "$O/probe.ini"
grep -qx 'Path1=../../out/ddr1848-return/physical.bin' "$O/probe.ini"
grep -qx 'Path1=../../out/ddr1848-emmc/code472.bin' "$O/probe.ini"
rm -f "$O/rk3588-emmc-probe-RAM-ONLY.bin"
(cd "$R" && ./tools/boot_merger ../../"$O"/probe.ini)
test -s "$O/rk3588-emmc-probe-RAM-ONLY.bin"
echo 'RAM ONLY: use db only. UART results; CODE472 has no USB service.'

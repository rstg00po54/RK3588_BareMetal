#!/bin/sh
# RAM-only self DDR -> BootROM -> RockUSB + eMMC read-only CODE472.
set -eu
cd "$(dirname "$0")/../.."
if [ "${HOT_ONLY:-0}" != 1 ]; then
    DDR_STAGE2=return sh archive/build/build-ddr1848-physical.sh
fi
O=out/self-usbplug-emmc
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
"$CC" -Demmc_probe_main=usb_main -c "$D/entry.S" -o "$obj/entry.o"
"$CC" -c "$D/mmu_probe.S" -o "$obj/mmu_probe.o"
for f in "$D/rockusb.c" "$D/rockusb/log.c" "$D/rockusb/reboot.c" "$D/rockusb/performance.c" "$D/main.c" "$D/mmu_layout.c" "$D/app_manager.c" "$D/shell/shell.c" src/drivers/usb/rk3588_usb2_hw.c src/drivers/usb/usb_bot.c src/drivers/usb/usb_descriptors.c src/drivers/usb/dwc3_ep.c "$E/rk3588_emmc.c" "$E/rk3588_sdhci.c" "$E/rk3588_mmc_card.c" src/drivers/ddr/physical/memops.c; do
    name=$(basename "${f%.c}")
    if [ "$name" = rockusb ]; then name=usb_rock_emmc472; fi
    "$CC" $flags -I"$E" -I"$D" -Isrc/include -Isrc/drivers/usb -c "$f" -o "$obj/$name.o"
done
"$CC" -nostdlib -static -no-pie -Wl,--build-id=none,--no-undefined,-T,"$D/probe.ld",-Map,"$O/code472.map" "$obj"/*.o -o "$O/code472.elf"
"$OBJCOPY" -O binary "$O/code472.elf" "$O/code472.bin"
python3 -c 'import pathlib,sys; p=pathlib.Path(sys.argv[1]); b=p.read_bytes(); b+=bytes((-len(b))%4); p.write_bytes(b); assert 0<len(b)<=65536; print("CODE472 raw bytes",len(b))' "$O/code472.bin"
if [ "${HOT_ONLY:-0}" = 1 ]; then
    echo "Hotload raw image: $O/code472.bin"
    exit 0
fi
sed -e 's@^Path1=bin/rk35/rk3588_ddr_.*@Path1=../../out/ddr1848-return/physical.bin@' \
    -e 's@^Path1=bin/rk35/rk3588_usbplug_.*@Path1=../../out/self-usbplug-emmc/code472.bin@' \
    -e 's@^FlashData=.*@FlashData=../../out/ddr1848-return/physical.bin@' \
    -e 's@^FlashBoot=.*@FlashBoot=../../out/self-usbplug-emmc/code472.bin@' \
    -e 's@^PATH=.*@PATH=../../out/self-usbplug-emmc/rk3588-self-usbplug-emmc.bin@' \
    -e 's@^NEWIDB=true@NEWIDB=false@' \
    "$R/RKBOOT/RK3588MINIALL.ini" > "$O/probe.ini"
grep -qx 'Path1=../../out/ddr1848-return/physical.bin' "$O/probe.ini"
grep -qx 'Path1=../../out/self-usbplug-emmc/code472.bin' "$O/probe.ini"
rm -f "$O/rk3588-self-usbplug-emmc.bin"
(cd "$R" && ./tools/boot_merger ../../"$O"/probe.ini)
test -s "$O/rk3588-self-usbplug-emmc.bin"
echo 'RAM ONLY: db, ld, td, rcb, rfi, rl (128 sectors per CBW). V9 hotload: raw CODE472 only; no storage write or erase.'

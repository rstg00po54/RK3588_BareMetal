#!/bin/sh
# RAM-only self DDR -> BootROM -> known read-only CODE472 reference.
set -eu
cd "$(dirname "$0")/../.."
DDR_STAGE2=return sh archive/build/build-ddr1848-physical.sh
O=out/ddr1848-return
R=reference/rkbin
CROSS_COMPILE=${CROSS_COMPILE:-aarch64-linux-gnu-}
"${CROSS_COMPILE}gcc" -c -ffreestanding archive/usb/usb472_ddr_reference.S -o "$O/reference.o"
"${CROSS_COMPILE}ld" -Ttext=0 --entry=_start -o "$O/reference.elf" "$O/reference.o"
"${CROSS_COMPILE}objcopy" -O binary -j .text "$O/reference.elf" "$O/reference.bin"
test -s "$O/reference.bin"
sed -e 's@^Path1=bin/rk35/rk3588_ddr_.*@Path1=../../out/ddr1848-return/physical.bin@' \
    -e 's@^Path1=bin/rk35/rk3588_usbplug_.*@Path1=../../out/ddr1848-return/reference.bin@' \
    -e 's@^FlashData=.*@FlashData=../../out/ddr1848-return/physical.bin@' \
    -e 's@^FlashBoot=.*@FlashBoot=../../out/ddr1848-return/reference.bin@' \
    -e 's@^PATH=.*@PATH=../../out/ddr1848-return/rk3588-ddr1848-handoff.bin@' \
    -e 's@^NEWIDB=true@NEWIDB=false@' \
    "$R/RKBOOT/RK3588MINIALL.ini" > "$O/handoff.ini"
test "$(grep -c '^Path1=../../out/ddr1848-return/' "$O/handoff.ini")" -eq 2
rm -f "$O/rk3588-ddr1848-handoff.bin"
(cd "$R" && ./tools/boot_merger ../../"$O"/handoff.ini)
test -s "$O/rk3588-ddr1848-handoff.bin"
echo 'RAM ONLY: self DDR CODE471 -> BootROM return -> read-only CODE472. Use db only.'

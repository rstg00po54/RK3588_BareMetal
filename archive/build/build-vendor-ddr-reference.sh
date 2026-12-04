#!/bin/sh
# Reference experiment only: vendor CODE471 and fixed read-only CODE472.
# USB RAM download only. Never flash this diagnostic container.
set -eu
cd "$(dirname "$0")/../.."
O=out/vendor-ddr-reference
R=reference/rkbin
CROSS_COMPILE=${CROSS_COMPILE:-aarch64-linux-gnu-}
mkdir -p "$O"
"${CROSS_COMPILE}gcc" -c -ffreestanding archive/usb/usb472_ddr_reference.S -o "$O/reference.o"
"${CROSS_COMPILE}ld" -Ttext=0 --entry=_start -o "$O/reference.elf" "$O/reference.o"
"${CROSS_COMPILE}objcopy" -O binary -j .text "$O/reference.elf" "$O/reference.bin"
test -s "$O/reference.bin"
sed -e 's@^Path1=bin/rk35/rk3588_usbplug_v1.11.bin.*@Path1=../../out/vendor-ddr-reference/reference.bin@' \
    -e 's@^FlashBoot=.*@FlashBoot=../../out/vendor-ddr-reference/reference.bin@' \
    -e 's@^PATH=.*@PATH=../../out/vendor-ddr-reference/rk3588-vendor-ddr-reference.bin@' \
    -e 's@^NEWIDB=true@NEWIDB=false@' \
    "$R/RKBOOT/RK3588MINIALL.ini" > "$O/reference.ini"
(cd "$R" && ./tools/boot_merger ../../"$O"/reference.ini)
test -s "$O/rk3588-vendor-ddr-reference.bin"
echo 'RAM only: use rkdeveloptool db; collect UART, power cycle afterward.'

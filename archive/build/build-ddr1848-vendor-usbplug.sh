#!/bin/sh
# RAM-only integration test: verified self DDR CODE471, stock USBPlug CODE472.
# Never use ul, wl, ef or any storage-writing command with this test loader.
set -eu
cd "$(dirname "$0")/../.."
DDR_STAGE2=return sh archive/build/build-ddr1848-physical.sh
O=out/ddr1848-return
R=reference/rkbin
test -s "$R/bin/rk35/rk3588_usbplug_v1.11.bin"
sed -e 's@^Path1=bin/rk35/rk3588_ddr_.*@Path1=../../out/ddr1848-return/physical.bin@' \
    -e 's@^FlashData=.*@FlashData=../../out/ddr1848-return/physical.bin@' \
    -e 's@^PATH=.*@PATH=../../out/ddr1848-return/rk3588-ddr1848-vendor-usbplug.bin@' \
    -e 's@^NEWIDB=true@NEWIDB=false@' \
    "$R/RKBOOT/RK3588MINIALL.ini" > "$O/vendor-usbplug.ini"
grep -qx 'Path1=../../out/ddr1848-return/physical.bin' "$O/vendor-usbplug.ini"
grep -qx 'Path1=bin/rk35/rk3588_usbplug_v1.11.bin' "$O/vendor-usbplug.ini"
rm -f "$O/rk3588-ddr1848-vendor-usbplug.bin"
(cd "$R" && ./tools/boot_merger ../../"$O"/vendor-usbplug.ini)
test -s "$O/rk3588-ddr1848-vendor-usbplug.bin"
echo 'RAM ONLY: self DDR CODE471 + stock USBPlug v1.11 CODE472. Use db and read-only diagnostics only.'

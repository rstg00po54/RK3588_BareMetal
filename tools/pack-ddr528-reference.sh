#!/usr/bin/env bash
# Vendor-only comparison, no storage or USB commands. Never patch source blob.
set -euo pipefail
cd "$(dirname "$0")/.."
r=reference/rkbin
o=out/ddr528-bus-diag
src="$r/bin/rk35/rk3588_ddr_lp4_1848MHz_lp5_2400MHz_v1.18.bin"
dst="$o/vendor-ddr528.bin"
test -s "$o/reference.bin"
printf '%s  %s\n' 26e6d5213061dde0d8cb9aceb322c4706b864365 "$src" | sha1sum -c -
cp "$src" "$dst"
# SHA1 above is raw file content; Git blob ID is 8d5e55ebf63d94618b448b79757b1f07733fd076.
# Use only the documented frequency and DFS knobs. Leave other fields blank.
sed -e 's/^lp4x_freq=.*/lp4x_freq=528/' \
    -e 's/^dfs_disable=.*/dfs_disable=1/' \
    -e 's/^boot_fsp=.*/boot_fsp=0/' \
    "$r/tools/ddrbin_param.txt" > "$o/params528.txt"
python3 "$r/tools/ddrbin_tool.py" rk3588 "$o/params528.txt" "$dst"
rm -f "$o/params528-readback.txt"
python3 "$r/tools/ddrbin_tool.py" rk3588 -g "$o/params528-readback.txt" "$dst"
# The vendor Python CLI may print an error without a nonzero exit code.
# Require exact parsed values before packing, including FSP selection.
grep -Fx 'lp4x_freq=528' "$o/params528-readback.txt"
grep -Fx 'dfs_disable=1' "$o/params528-readback.txt"
grep -Fx 'boot_fsp=0' "$o/params528-readback.txt"
sed -e 's@^Path1=bin/rk35/rk3588_ddr_lp4_1848MHz_lp5_2400MHz_v1.18.bin.*@Path1=../../out/ddr528-bus-diag/vendor-ddr528.bin@' \
    -e 's@^FlashData=.*@FlashData=../../out/ddr528-bus-diag/vendor-ddr528.bin@' \
    -e 's@^Path1=bin/rk35/rk3588_usbplug_v1.11.bin.*@Path1=../../out/ddr528-bus-diag/reference.bin@' \
    -e 's@^FlashBoot=.*@FlashBoot=../../out/ddr528-bus-diag/reference.bin@' \
    -e 's@^PATH=.*@PATH=../../out/ddr528-bus-diag/vendor-ref528.bin@' \
    "$r/RKBOOT/RK3588MINIALL.ini" > "$o/ref528.ini"
rm -f "$o/vendor-ref528.bin"
(cd "$r" && ./tools/boot_merger ../../out/ddr528-bus-diag/ref528.ini)
test -s "$o/vendor-ref528.bin"
# Confirm the original did not change.
printf '%s  %s\n' 26e6d5213061dde0d8cb9aceb322c4706b864365 "$src" | sha1sum -c -
echo 'RAM ONLY: db, never flash; verify LPDDR4X 528MHz in UART'

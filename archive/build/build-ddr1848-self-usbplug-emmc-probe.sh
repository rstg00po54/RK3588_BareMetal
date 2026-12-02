#!/bin/sh
# 自研 DDR CODE471 + 自研 RockUSB + eMMC readonly probe CODE472；仅 RAM 下载。
set -eu
cd "$(dirname "$0")/../.."
DDR_STAGE2=return sh archive/build/build-ddr1848-physical.sh
O=out/self-usbplug-emmc-probe
R=reference/rkbin
CC=${AARCH64_CC:-${CROSS_COMPILE:-aarch64-linux-gnu-}gcc}
OBJCOPY=${AARCH64_OBJCOPY:-${CROSS_COMPILE:-aarch64-linux-gnu-}objcopy}
mkdir -p "$O"
cat > "$O/usb_emmc_probe472.ld" <<'EOF'
ENTRY(_start)
SECTIONS {
 . = 0;
 .text : { KEEP(*(.text.entry)) *(.text .text.*) }
 .rodata : ALIGN(8) { *(.rodata .rodata.*) }
 .data : ALIGN(8) { *(.data .data.*) }
 .bss : { *(.bss .bss.* COMMON) }
 __image_end = .;
 /DISCARD/ : { *(.comment .note* .eh_frame*) }
}
ASSERT(_start == 0, "bad CODE472 entry")
ASSERT(SIZEOF(.bss) == 0, "unexpected BSS")
ASSERT(. <= 16384, "CODE472 too large")
EOF
"$CC" -Os -std=c11 -ffreestanding -fpie -fno-builtin -fno-stack-protector \
    -fno-unwind-tables -fno-asynchronous-unwind-tables -mgeneral-regs-only \
    -Wall -Wextra -Werror -c archive/usb/usb_emmc_probe472.c -o "$O/usb_emmc_probe472.o"
"$CC" -nostdlib -static -no-pie -Wl,--build-id=none,--no-undefined,-T,"$O/usb_emmc_probe472.ld" \
    "$O/usb_emmc_probe472.o" -o "$O/usb_emmc_probe472.elf"
"$OBJCOPY" -O binary "$O/usb_emmc_probe472.elf" "$O/usb_emmc_probe472.bin"
python3 -c 'import pathlib,sys; p=pathlib.Path(sys.argv[1]); b=p.read_bytes(); b+=bytes((-len(b))%4); assert 0<len(b)<=16384; p.write_bytes(b); print("CODE472 raw bytes",len(b))' "$O/usb_emmc_probe472.bin"
sed -e 's@^Path1=bin/rk35/rk3588_ddr_.*@Path1=../../out/ddr1848-return/physical.bin@' \
    -e 's@^Path1=bin/rk35/rk3588_usbplug_.*@Path1=../../out/self-usbplug-emmc-probe/usb_emmc_probe472.bin@' \
    -e 's@^FlashData=.*@FlashData=../../out/ddr1848-return/physical.bin@' \
    -e 's@^FlashBoot=.*@FlashBoot=../../out/self-usbplug-emmc-probe/usb_emmc_probe472.bin@' \
    -e 's@^PATH=.*@PATH=../../out/self-usbplug-emmc-probe/rk3588-self-usbplug-emmc-probe.bin@' \
    -e 's@^NEWIDB=true@NEWIDB=false@' \
    "$R/RKBOOT/RK3588MINIALL.ini" > "$O/usb_emmc_probe472.ini"
grep -qx 'Path1=../../out/ddr1848-return/physical.bin' "$O/usb_emmc_probe472.ini"
grep -qx 'Path1=../../out/self-usbplug-emmc-probe/usb_emmc_probe472.bin' "$O/usb_emmc_probe472.ini"
rm -f "$O/rk3588-self-usbplug-emmc-probe.bin"
(cd "$R" && ./tools/boot_merger ../../"$O"/usb_emmc_probe472.ini)
test -s "$O/rk3588-self-usbplug-emmc-probe.bin"
echo 'RAM ONLY: self DDR CODE471 + self RockUSB + eMMC readonly probe CODE472. Use db only; no storage commands.'

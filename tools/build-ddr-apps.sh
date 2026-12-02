#!/bin/sh
# 独立应用，无需编译 DDR 或 Loader。
set -eu
cd "$(dirname "$0")/.."
O=out/ddr-apps
A=boot/ddr_app
M=drivers/display/mipi
CROSS_COMPILE=${CROSS_COMPILE:-aarch64-linux-gnu-}
CC=${AARCH64_CC:-${CROSS_COMPILE}gcc}
LD=${AARCH64_LD:-${CROSS_COMPILE}ld}
OBJCOPY=${AARCH64_OBJCOPY:-${CROSS_COMPILE}objcopy}
mkdir -p "$O"
flags='-Os -std=c11 -Wall -Wextra -Werror -ffreestanding -fno-builtin -fpie -fno-stack-protector -fno-unwind-tables -fno-asynchronous-unwind-tables -mgeneral-regs-only -mstrict-align'
for name in hello emmc; do
    kind=0
    [ "$name" != emmc ] || kind=2
    "$CC" -DAPP_KIND=$kind -c "$A/entry.S" -o "$O/$name-entry.o"
    "$CC" $flags -c "$A/$name.c" -o "$O/$name.o"
    "$LD" -T "$A/link.ld" "$O/$name-entry.o" "$O/$name.o" -o "$O/$name.elf"
    "$OBJCOPY" -O binary "$O/$name.elf" "$O/$name.bin"
done
defs='-DMIPI_DDR_APP -DMIPI_PMU_TEST -DMIPI_REG_PROBE -DMIPI_PLL_TEST -DMIPI_LANE_TEST -DMIPI_HOST_TEST -DMIPI_PANEL_GPIO_TEST -DMIPI_PANEL_INIT_TEST -DMIPI_PANEL_READ_TEST -DMIPI_VIDEO_TEST -DMIPI_IPI_TEST -DMIPI_FB_TEST -DMIPI_FB_ROUTE_TEST -DMIPI_FB_AXI_TEST -DMIPI_FB_BUS_TEST -DMIPI_FB_WINDOW_TEST -DMIPI_ORDERED_STOP_TEST -DMIPI_C_DRAW_TEST'
"$CC" $defs -c "$M/diag/code472.S" -o "$O/mipi-entry.o"
"$CC" $flags -ffixed-x18 -fno-tree-loop-distribute-patterns -I"$M/include" -c "$M/src/fb_draw.c" -o "$O/mipi-draw.o"
"$CC" $flags -ffixed-x18 -I"$M/include" -c "$M/diag/fb_demo.c" -o "$O/mipi-demo.o"
"$CC" $flags -ffixed-x18 -fno-tree-loop-distribute-patterns -c boot/ddr1848/physical/memops.c -o "$O/mipi-memops.o"
"$LD" -T "$M/diag/code472_c.ld" "$O/mipi-entry.o" "$O/mipi-draw.o" "$O/mipi-demo.o" "$O/mipi-memops.o" -o "$O/mipi.elf"
"$OBJCOPY" -O binary -j .text "$O/mipi.elf" "$O/mipi.bin"
python3 - "$O" <<'PY'
import pathlib, struct, sys
for name, kind in [('hello', 0), ('emmc', 2), ('mipi', 1)]:
    p = pathlib.Path(sys.argv[1]) / (name + '.bin')
    b = p.read_bytes()
    assert 20 <= len(b) <= 65536 and len(b)%4 == 0
    assert struct.unpack_from('<4I', b) == (0x31504144, 1, 16, kind)
    print(name, len(b), 'bytes; DAP1 header pass')
PY

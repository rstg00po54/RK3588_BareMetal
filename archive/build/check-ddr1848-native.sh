#!/bin/sh
# Offline only: no boot container, no binary packaging, no USB or physical MMIO.
set -eu
cd "$(dirname "$0")/../.."
D=src/drivers/ddr
N="$D/vendor"
V=out/ddr1848-model
S=$V/unified/src
O=out/ddr1848-native-audit
test -f "$S/probe.c"
grep -q '#ifndef VENDOR1848_PREFIX' "$S/probe.c"
mkdir -p "$O"
# The importer may stage a copy of the prefix in S; use current branch versions.
set --
for f in "$S"/*.c; do
 case "$f" in */vendor1848_*) continue;; esac
 set -- "$@" "$f"
done
set -- "$@" "$N"/vendor1848_*.c
cc -std=c11 -O2 -Wall -Wextra -Werror -DVENDOR1848_PREFIX -shared -fPIC -I"$N" -I"$D" -I"$S" "$@" "$D/audit/model_report.c" -o "$O/combined.so"
python3 "$D/audit/combined.py" "$(realpath "$V")" "$(realpath "$O/combined.so")"
flags='-target aarch64-none-elf -std=c11 -Oz -flto -ffreestanding -fno-builtin -fno-stack-protector -fno-unwind-tables -fno-asynchronous-unwind-tables -mgeneral-regs-only -ffunction-sections -fdata-sections -Wall -Wextra -Werror -DVENDOR1848_PREFIX'
# Use isolated object directory; never link stale or unrelated objects.
obj=$(mktemp -d "$O/objects.XXXXXX")
trap 'rm -rf "$obj"' EXIT
for f in "$@" "$D/audit/link.c"; do
 clang $flags -I"$N" -I"$D" -I"$S" -c "$f" -o "$obj/$(basename "${f%.c}").o"
done
clang -target aarch64-none-elf -Oz -ffreestanding -fno-builtin -Wall -Wextra -Werror -ffunction-sections -c "$D/audit/runtime.c" -o "$obj/runtime.o"
ld.lld --gc-sections -T "$D/audit/split.ld" -Map="$O/split.map" "$obj"/*.o -o "$O/split.elf"
size "$O/split.elf"
readelf -Ws "$O/split.elf" | grep -E '(__code_end|__state_end|workspace$|result$)'
echo 'PASS link-only dual-slot layout; NOT bootable firmware'

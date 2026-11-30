#!/usr/bin/env bash
# Build a RAM-only 528 MHz vendor CODE471 + instrumented CODE472 reference.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root"
r=reference/rkbin
o=out/ddr528-bus-diag
src="$r/bin/rk35/rk3588_ddr_lp4_1848MHz_lp5_2400MHz_v1.18.bin"
dst="$o/vendor-ddr528.bin"
spl="$r/bin/rk35/rk3588_spl_v1.13.bin"
test -s "$spl"
test -s "$o/reference.bin"
printf '%s  %s\n' 26e6d5213061dde0d8cb9aceb322c4706b864365 "$src" | sha1sum -c -
cp "$src" "$dst"
# Use only documented frequency/DFS knobs; verify tool readback before packing.
sed -e 's/^lp4x_freq=.*/lp4x_freq=528/' \
    -e 's/^dfs_disable=.*/dfs_disable=1/' \
    -e 's/^boot_fsp=.*/boot_fsp=0/' \
    "$r/tools/ddrbin_param.txt" > "$o/params528.txt"
python3 "$r/tools/ddrbin_tool.py" rk3588 "$o/params528.txt" "$dst"
rm -f "$o/params528-readback.txt"
python3 "$r/tools/ddrbin_tool.py" rk3588 -g "$o/params528-readback.txt" "$dst"
grep -Fx 'lp4x_freq=528' "$o/params528-readback.txt"
grep -Fx 'dfs_disable=1' "$o/params528-readback.txt"
grep -Fx 'boot_fsp=0' "$o/params528-readback.txt"
# CODE471 = modified DDR init; CODE472 = our read-only marker/probe.
# FlashData remains DDR init. FlashBoot MUST remain the original SPL.
sed -e 's@^Path1=bin/rk35/rk3588_ddr_lp4_1848MHz_lp5_2400MHz_v1.18.bin.*@Path1=../../out/ddr528-bus-diag/vendor-ddr528.bin@' \
    -e 's@^FlashData=.*@FlashData=../../out/ddr528-bus-diag/vendor-ddr528.bin@' \
    -e 's@^Path1=bin/rk35/rk3588_usbplug_v1.11.bin.*@Path1=../../out/ddr528-bus-diag/reference.bin@' \
    -e 's@^PATH=.*@PATH=../../out/ddr528-bus-diag/vendor-ref528.bin@' \
    "$r/RKBOOT/RK3588MINIALL.ini" > "$o/ref528.ini"
grep -Fx 'Path1=../../out/ddr528-bus-diag/vendor-ddr528.bin' "$o/ref528.ini"
grep -Fx 'Path1=../../out/ddr528-bus-diag/reference.bin' "$o/ref528.ini"
grep -Fx 'FlashBoot=bin/rk35/rk3588_spl_v1.13.bin' "$o/ref528.ini"
rm -f "$o/vendor-ref528.bin"
(cd "$r" && ./tools/boot_merger ../../out/ddr528-bus-diag/ref528.ini)
test -s "$o/vendor-ref528.bin"
# Parse the merged LDR container, validate its Rockchip CRC, table layout,
# every payload boundary, both RAM-download stages, and the preserved FlashBoot.
python3 - "out/ddr528-bus-diag/vendor-ref528.bin" \
    "out/ddr528-bus-diag/vendor-ddr528.bin" \
    "out/ddr528-bus-diag/reference.bin" \
    "reference/rkbin/bin/rk35/rk3588_spl_v1.13.bin" <<'PY'
import pathlib
import struct
import sys

loader, ddr, ref, spl = (pathlib.Path(x).read_bytes() for x in sys.argv[1:])
u32 = lambda b, p: struct.unpack_from("<I", b, p)[0]

def fail(message):
    raise SystemExit("loader verification failed: " + message)

if len(loader) < 106:
    fail(f"file too short: {len(loader)} bytes")
if loader[:4] != b"LDR ":
    fail(f"expected NEWIDB LDR header, got {loader[:4]!r}")
header_size = struct.unpack_from("<H", loader, 4)[0]
if header_size != 102:
    fail(f"unexpected header size: {header_size}")
if loader[44] != 1:
    fail(f"expected RC4 disabled flag=1, got {loader[44]}")

# Rockchip's crc32_sum: non-reflected CRC-32/0x04C11DB7, init=0,
# no final XOR. The stored trailer is a little-endian uint32.
def rockchip_crc32(data):
    crc = 0
    for byte in data:
        crc ^= byte << 24
        for _ in range(8):
            if crc & 0x80000000:
                crc = ((crc << 1) ^ 0x04C11DB7) & 0xFFFFFFFF
            else:
                crc = (crc << 1) & 0xFFFFFFFF
    return crc

stored_crc = u32(loader, len(loader) - 4)
actual_crc = rockchip_crc32(loader[:-4])
if stored_crc != actual_crc:
    fail(f"CRC mismatch: stored=0x{stored_crc:08x}, calculated=0x{actual_crc:08x}")

n471, o471, es471 = loader[25], u32(loader, 26), loader[30]
n472, o472, es472 = loader[31], u32(loader, 32), loader[36]
nldr, oldr, esldr = loader[37], u32(loader, 38), loader[42]
if (n471, n472, nldr) != (2, 1, 3):
    fail(f"unexpected entry counts: CODE471={n471}, CODE472={n472}, LOADER={nldr}")
if (es471, es472, esldr) != (57, 57, 57):
    fail(f"unexpected entry sizes: {(es471, es472, esldr)}")
if (o471, o472, oldr) != (102, 216, 273):
    fail(f"unexpected table offsets: {(o471, o472, oldr)}")

def read_group(group, count, offset, entry_size, expected_type):
    entries = []
    for i in range(count):
        p = offset + i * entry_size
        if p + entry_size > len(loader) - 4:
            fail(f"{group}[{i}] entry header outside file")
        typ = u32(loader, p + 1)
        raw_name = loader[p + 5:p + 45]
        try:
            name = raw_name.decode("utf-16le").split("\0", 1)[0]
        except UnicodeDecodeError as e:
            fail(f"{group}[{i}] has invalid UTF-16 name: {e}")
        data_off = u32(loader, p + 45)
        data_size = u32(loader, p + 49)
        delay = u32(loader, p + 53)
        if typ != expected_type:
            fail(f"{group}[{i}] {name!r}: type={typ}, expected={expected_type}")
        if not name or data_size == 0:
            fail(f"{group}[{i}] has empty name or payload")
        if data_size % 2048:
            fail(f"{group}[{i}] {name}: payload size {data_size} is not 2-KiB aligned")
        if data_off < header_size + 57 * (n471 + n472 + nldr):
            fail(f"{group}[{i}] {name}: payload overlaps entry tables")
        if data_off + data_size > len(loader) - 4:
            fail(f"{group}[{i}] {name}: payload exceeds file")
        entries.append({
            "group": group, "type": typ, "name": name,
            "offset": data_off, "size": data_size, "delay": delay,
        })
    return entries

entries471 = read_group("CODE471", n471, o471, es471, 1)
entries472 = read_group("CODE472", n472, o472, es472, 2)
entriesldr = read_group("LOADER", nldr, oldr, esldr, 4)
entries = entries471 + entries472 + entriesldr

expected_names = {
    "CODE471": ["UsbHead", "vendor-ddr528"],
    "CODE472": ["reference"],
    "LOADER": ["FlashHead", "FlashData", "FlashBoot"],
}
for group, got in (
    ("CODE471", entries471),
    ("CODE472", entries472),
    ("LOADER", entriesldr),
):
    names = [e["name"] for e in got]
    if names != expected_names[group]:
        fail(f"{group} entry order/names are {names!r}, expected {expected_names[group]!r}")

# All data blocks must be contiguous and finish immediately before the CRC.
cursor = header_size + 57 * (n471 + n472 + nldr)
for e in entries:
    if e["offset"] != cursor:
        fail(f"{e['group']} {e['name']}: offset={e['offset']}, expected contiguous offset={cursor}")
    cursor += e["size"]
if cursor != len(loader) - 4:
    fail(f"last payload ends at {cursor}, CRC begins at {len(loader)-4}")

def verify_raw_payload(entry, source, label):
    padded_size = (len(source) + 2047) & ~2047
    if entry["size"] != padded_size:
        fail(f"{label}: packed size={entry['size']}, expected padded size={padded_size}")
    expected = source + b"\0" * (padded_size - len(source))
    actual = loader[entry["offset"]:entry["offset"] + entry["size"]]
    if actual != expected:
        fail(f"{label}: packed bytes differ from source plus 2-KiB zero padding")
    print(f"verified {entry['group']}: {entry['name']}, source={len(source)}, packed={entry['size']}, mode=raw")

verify_raw_payload(entries471[1], ddr, "CODE471 vendor DDR")
verify_raw_payload(entries472[0], ref, "CODE472 reference")
verify_raw_payload(entriesldr[1], ddr, "LOADER FlashData")
verify_raw_payload(entriesldr[2], spl, "LOADER FlashBoot")

for e in (entries471[0], entriesldr[0]):
    if e["size"] != 2048:
        fail(f"{e['name']}: expected 2048-byte generated header, got {e['size']}")
    print(f"verified generated header: {e['group']} {e['name']} ({e['size']} bytes)")

print(f"verified LDR header: version=0x{u32(loader, 6):x}, RC4 disabled")
print(f"verified Rockchip CRC32: 0x{stored_crc:08x}")
print("verified: CODE471 vendor DDR + CODE472 custom diagnostic")
print("verified: FlashData uses the same vendor DDR; FlashBoot matches the original vendor SPL")
PY
echo 'RAM ONLY: use rkdeveloptool db; NEVER flash this diagnostic loader.'

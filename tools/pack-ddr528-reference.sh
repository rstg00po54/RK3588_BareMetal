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
    fail(f"expected LDR rc4_flag=1, got {loader[44]}")

# Mirror the exact lookup table and update operation in Rockchip boot_merger.c.
# Do not regenerate this table from the polynomial: the vendor table contains
# values that differ from a mathematically generated CRC-32 table.
ROCKCHIP_CRC_TABLE = (
    0x00000000, 0x04c10db7, 0x09821b6e, 0x0d4316d9,
    0x130436dc, 0x17c53b6b, 0x1a862db2, 0x1e472005,
    0x26086db8, 0x22c9600f, 0x2f8a76d6, 0x2b4b7b61,
    0x350c5b64, 0x31cd56d3, 0x3c8e400a, 0x384f4dbd,
    0x4c10db70, 0x48d1d6c7, 0x4592c01e, 0x4153cda9,
    0x5f14edac, 0x5bd5e01b, 0x5696f6c2, 0x5257fb75,
    0x6a18b6c8, 0x6ed9bb7f, 0x639aada6, 0x675ba011,
    0x791c8014, 0x7ddd8da3, 0x709e9b7a, 0x745f96cd,
    0x9821b6e0, 0x9ce0bb57, 0x91a3ad8e, 0x9562a039,
    0x8b25803c, 0x8fe48d8b, 0x82a79b52, 0x866696e5,
    0xbe29db58, 0xbae8d6ef, 0xb7abc036, 0xb36acd81,
    0xad2ded84, 0xa9ece033, 0xa4aff6ea, 0xa06efb5d,
    0xd4316d90, 0xd0f06027, 0xddb376fe, 0xd9727b49,
    0xc7355b4c, 0xc3f456fb, 0xceb74022, 0xca764d95,
    0xf2390028, 0xf6f80d9f, 0xfbbb1b46, 0xff7a16f1,
    0xe13d36f4, 0xe5fc3b43, 0xe8bf2d9a, 0xec7e202d,
    0x34826077, 0x30436dc0, 0x3d007b19, 0x39c176ae,
    0x278656ab, 0x23475b1c, 0x2e044dc5, 0x2ac54072,
    0x128a0dcf, 0x164b0078, 0x1b0816a1, 0x1fc91b16,
    0x018e3b13, 0x054f36a4, 0x080c207d, 0x0ccd2dca,
    0x7892bb07, 0x7c53b6b0, 0x7110a069, 0x75d1adde,
    0x6b968ddb, 0x6f57806c, 0x621496b5, 0x66d59b02,
    0x5e9ad6bf, 0x5a5bdb08, 0x5718cdd1, 0x53d9c066,
    0x4d9ee063, 0x495fedd4, 0x441cfb0d, 0x40ddf6ba,
    0xaca3d697, 0xa862db20, 0xa521cdf9, 0xa1e0c04e,
    0xbfa7e04b, 0xbb66edfc, 0xb625fb25, 0xb2e4f692,
    0x8aabbb2f, 0x8e6ab698, 0x8329a041, 0x87e8adf6,
    0x99af8df3, 0x9d6e8044, 0x902d969d, 0x94ec9b2a,
    0xe0b30de7, 0xe4720050, 0xe9311689, 0xedf01b3e,
    0xf3b73b3b, 0xf776368c, 0xfa352055, 0xfef42de2,
    0xc6bb605f, 0xc27a6de8, 0xcf397b31, 0xcbf87686,
    0xd5bf5683, 0xd17e5b34, 0xdc3d4ded, 0xd8fc405a,
    0x6904c0ee, 0x6dc5cd59, 0x6086db80, 0x6447d637,
    0x7a00f632, 0x7ec1fb85, 0x7382ed5c, 0x7743e0eb,
    0x4f0cad56, 0x4bcda0e1, 0x468eb638, 0x424fbb8f,
    0x5c089b8a, 0x58c9963d, 0x558a80e4, 0x514b8d53,
    0x25141b9e, 0x21d51629, 0x2c9600f0, 0x28570d47,
    0x36102d42, 0x32d120f5, 0x3f92362c, 0x3b533b9b,
    0x031c7626, 0x07dd7b91, 0x0a9e6d48, 0x0e5f60ff,
    0x101840fa, 0x14d94d4d, 0x199a5b94, 0x1d5b5623,
    0xf125760e, 0xf5e47bb9, 0xf8a76d60, 0xfc6660d7,
    0xe22140d2, 0xe6e04d65, 0xeba35bbc, 0xef62560b,
    0xd72d1bb6, 0xd3ec1601, 0xdeaf00d8, 0xda6e0d6f,
    0xc4292d6a, 0xc0e820dd, 0xcdab3604, 0xc96a3bb3,
    0xbd35ad7e, 0xb9f4a0c9, 0xb4b7b610, 0xb076bba7,
    0xae319ba2, 0xaaf09615, 0xa7b380cc, 0xa3728d7b,
    0x9b3dc0c6, 0x9ffccd71, 0x92bfdba8, 0x967ed61f,
    0x8839f61a, 0x8cf8fbad, 0x81bbed74, 0x857ae0c3,
    0x5d86a099, 0x5947ad2e, 0x5404bbf7, 0x50c5b640,
    0x4e829645, 0x4a439bf2, 0x47008d2b, 0x43c1809c,
    0x7b8ecd21, 0x7f4fc096, 0x720cd64f, 0x76cddbf8,
    0x688afbfd, 0x6c4bf64a, 0x6108e093, 0x65c9ed24,
    0x11967be9, 0x1557765e, 0x18146087, 0x1cd56d30,
    0x02924d35, 0x06534082, 0x0b10565b, 0x0fd15bec,
    0x379e1651, 0x335f1be6, 0x3e1c0d3f, 0x3add0088,
    0x249a208d, 0x205b2d3a, 0x2d183be3, 0x29d93654,
    0xc5a71679, 0xc1661bce, 0xcc250d17, 0xc8e400a0,
    0xd6a320a5, 0xd2622d12, 0xdf213bcb, 0xdbe0367c,
    0xe3af7bc1, 0xe76e7676, 0xea2d60af, 0xeeec6d18,
    0xf0ab4d1d, 0xf46a40aa, 0xf9295673, 0xfde85bc4,
    0x89b7cd09, 0x8d76c0be, 0x8035d667, 0x84f4dbd0,
    0x9ab3fbd5, 0x9e72f662, 0x9331e0bb, 0x97f0ed0c,
    0xafbfa0b1, 0xab7ead06, 0xa63dbbdf, 0xa2fcb668,
    0xbcbb966d, 0xb87a9bda, 0xb5398d03, 0xb1f880b4,
)
def rockchip_crc32(data):
    crc = 0
    for byte in data:
        crc = ((crc << 8) & 0xFFFFFFFF) ^ ROCKCHIP_CRC_TABLE[((crc >> 24) ^ byte) & 0xFF]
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

# boot_merger applies P_RC4 independently to each 512-byte block for every
# ENTRY_LOADER payload. Reinitializing RC4 per block is significant: one
# continuous RC4 stream does not match the Rockchip IDB representation.
RC4_KEY = bytes([124, 78, 3, 4, 85, 5, 9, 7, 45, 44, 123, 56, 23, 13, 23, 17])

def rockchip_rc4_block(data):
    s = list(range(256))
    j = 0
    for i in range(256):
        j = (j + s[i] + RC4_KEY[i & 15]) & 0xFF
        s[i], s[j] = s[j], s[i]
    i = j = 0
    out = bytearray(data)
    for n in range(len(out)):
        i = (i + 1) & 0xFF
        j = (j + s[i]) & 0xFF
        s[i], s[j] = s[j], s[i]
        out[n] ^= s[(s[i] + s[j]) & 0xFF]
    return bytes(out)

def rockchip_loader_transform(data):
    if len(data) % 512:
        fail(f"internal error: LOADER payload length {len(data)} is not 512-byte aligned")
    return b"".join(
        rockchip_rc4_block(data[i:i + 512])
        for i in range(0, len(data), 512)
    )

def verify_loader_payload(entry, source, label):
    padded_size = (len(source) + 2047) & ~2047
    if entry["size"] != padded_size:
        fail(f"{label}: packed size={entry['size']}, expected padded size={padded_size}")
    padded = source + b"\0" * (padded_size - len(source))
    expected = rockchip_loader_transform(padded)
    actual = loader[entry["offset"]:entry["offset"] + entry["size"]]
    if actual != expected:
        fail(f"{label}: bytes differ from Rockchip per-512-byte RC4 transform of source plus zero padding")
    print(f"verified {entry['group']}: {entry['name']}, source={len(source)}, packed={entry['size']}, mode=RC4-per-512-byte-block")

verify_raw_payload(entries471[1], ddr, "CODE471 vendor DDR")
verify_raw_payload(entries472[0], ref, "CODE472 reference")
verify_loader_payload(entriesldr[1], ddr, "LOADER FlashData")
verify_loader_payload(entriesldr[2], spl, "LOADER FlashBoot")

for e in (entries471[0], entriesldr[0]):
    if e["size"] != 2048:
        fail(f"{e['name']}: expected 2048-byte generated header, got {e['size']}")
    print(f"verified generated header: {e['group']} {e['name']} ({e['size']} bytes)")

print(f"verified LDR header: version=0x{u32(loader, 6):x}, rc4_flag={loader[44]}")
print(f"verified Rockchip CRC32: 0x{stored_crc:08x}")
print("verified: CODE471 vendor DDR + CODE472 custom diagnostic")
print("verified: FlashData and FlashBoot match Rockchip per-512-byte RC4 encoding")
PY
echo 'RAM ONLY: use rkdeveloptool db; NEVER flash this diagnostic loader.'

#!/usr/bin/env bash
# Build a RAM-only 528 MHz vendor CODE471 + instrumented CODE472 reference.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root"
r=reference/rkbin
o=out/ddr528-bus-diag
src="$r/bin/rk35/rk3588_ddr_lp4_1848MHz_lp5_2400MHz_v1.18.bin"
dst="$o/vendor-ddr528.bin"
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
# Parse the actual merged loader and verify both downloaded payloads, including
# Rockchip's RC4 transform and 2 KiB entry padding. This catches wrong CODE472.
python3 - "$o/vendor-ref528.bin" "$dst" "$o/reference.bin" <<'PY'
import pathlib, struct, sys
loader, ddr, ref = (pathlib.Path(x).read_bytes() for x in sys.argv[1:])
u32 = lambda b, p: struct.unpack_from("<I", b, p)[0]
if u32(loader, 0) != 0x544f4f42 or struct.unpack_from("<H", loader, 4)[0] != 102:
    raise SystemExit("invalid RKBOOT header")
n471, o471, es471 = loader[25], u32(loader, 26), loader[30]
n472, o472, es472 = loader[31], u32(loader, 32), loader[36]
if (n471, n472, es471, es472) != (1, 1, 57, 57):
    raise SystemExit(f"unexpected CODE471/CODE472 table: {(n471,n472,es471,es472)}")
def entry(off):
    if off + 57 > len(loader): raise SystemExit("entry outside loader")
    name = loader[off+5:off+45].decode("utf-16le").split("\0",1)[0]
    return (u32(loader, off+1), name, u32(loader, off+45), u32(loader, off+49))
def rc4(data):
    key=[124,78,3,4,85,5,9,7,45,44,123,56,23,13,23,17]
    s=list(range(256)); k=[key[i&15] for i in range(256)]; j=0
    for i in range(256):
        j=(j+s[i]+k[i])&255; s[i],s[j]=s[j],s[i]
    i=j=0; out=bytearray(data)
    for p in range(len(out)):
        i=(i+1)&255; j=(j+s[i])&255; s[i],s[j]=s[j],s[i]
        out[p] ^= s[(s[i]+s[j])&255]
    return bytes(out)
for off, want_type, want_name, source in ((o471,1,"vendor-ddr528",ddr),(o472,2,"reference",ref)):
    typ,name,dataoff,datasize=entry(off)
    if (typ,name)!=(want_type,want_name):
        raise SystemExit(f"wrong entry at {off}: type={typ} name={name!r}")
    expected_size=(len(source)+2047)&~2047
    if datasize!=expected_size or dataoff+datasize>len(loader)-4:
        raise SystemExit(f"bad {want_name} payload bounds/size")
    plain=source+b"\0"*(datasize-len(source))
    actual=loader[dataoff:dataoff+datasize]
    if actual==plain:
        mode="raw"
    elif actual==rc4(plain):
        mode="RC4"
    else:
        raise SystemExit(f"{want_name} payload differs from source (raw and RC4 checks failed)")
    print(f"verified CODE{want_type}: {name}, source={len(source)}, packed={datasize}, mode={mode}")
print("verified: CODE471 vendor DDR + CODE472 custom diagnostic; FlashBoot remains vendor SPL")
PY
printf '%s  %s\n' 26e6d5213061dde0d8cb9aceb322c4706b864365 "$src" | sha1sum -c -
echo 'RAM ONLY: use rkdeveloptool db; NEVER flash this diagnostic loader.'

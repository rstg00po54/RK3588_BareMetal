#!/usr/bin/env python3
"""RK3588 unsigned single-stage RKNS eMMC IDB, offline only.

Layout cross-checked against DualTachyon/rk3588-tools rk-format.h
and the --rkss --471 mode of rk-packsign.c. The single-stage unsigned
reference leaves word/image count, entry address, flags and counter zero.
This is not the USB BOOT/LDR container. No secure boot/OTP operations.
"""
import argparse
import hashlib
import os
from pathlib import Path
import struct
import tempfile

SECTOR = 512
HEADER = 2048
ENTRY = 0x78
DIGEST = 0x600
LIMIT = 512 * 1024
LBA = 64
NEXT = 2048


def sha(data):
    return hashlib.sha256(data).digest()


def verify(blob, raw):
    if not 4 <= len(raw) <= LIMIT or len(raw) % 4:
        raise ValueError("invalid CODE471 size")
    payload = raw + bytes((-len(raw)) % SECTOR)
    if len(blob) != HEADER + len(payload):
        raise ValueError("invalid IDB length")
    if LBA + len(blob) // SECTOR > NEXT:
        raise ValueError("IDB overlaps independent CODE472 slot")
    hdr = blob[:HEADER]
    if hdr[:4] != b"RKNS" or struct.unpack_from("<I", hdr, 12)[0] != 1:
        raise ValueError("invalid RKNS magic/hash flags")
    if struct.unpack_from("<HHIII", hdr, ENTRY) != (4, len(payload)//SECTOR, 0, 0, 0):
        raise ValueError("invalid single stage entry")
    if hdr[ENTRY+24:ENTRY+56] != sha(payload):
        raise ValueError("payload hash mismatch")
    if hdr[DIGEST:DIGEST+32] != sha(hdr[:DIGEST]):
        raise ValueError("header hash mismatch")
    if blob[HEADER:] != payload:
        raise ValueError("CODE471 payload mismatch")
    # Only the fields above are populated in the unsigned single-stage format.
    expected = bytearray(HEADER)
    expected[:4] = b"RKNS"
    struct.pack_into("<I", expected, 12, 1)
    struct.pack_into("<HH", expected, ENTRY, 4, len(payload)//SECTOR)
    expected[ENTRY+24:ENTRY+56] = sha(payload)
    expected[DIGEST:DIGEST+32] = sha(expected[:DIGEST])
    if hdr != expected:
        raise ValueError("unexpected nonzero IDB fields")


def build(raw):
    if not 4 <= len(raw) <= LIMIT or len(raw) % 4:
        raise ValueError("invalid CODE471 size")
    payload = raw + bytes((-len(raw)) % SECTOR)
    hdr = bytearray(HEADER)
    hdr[:4] = b"RKNS"
    struct.pack_into("<I", hdr, 12, 1)
    struct.pack_into("<HH", hdr, ENTRY, HEADER//SECTOR, len(payload)//SECTOR)
    hdr[ENTRY+24:ENTRY+56] = sha(payload)
    hdr[DIGEST:DIGEST+32] = sha(hdr[:DIGEST])
    blob = bytes(hdr) + payload
    verify(blob, raw)
    return blob


def selftest():
    raw = bytes(range(256))*512
    blob = build(raw)
    assert len(blob) == 133120
    assert struct.unpack_from("<HH", blob, ENTRY) == (4, 256)
    for pos in (0, ENTRY, DIGEST, HEADER, len(blob)-1):
        damaged = bytearray(blob)
        damaged[pos] ^= 1
        try:
            verify(damaged, raw)
        except ValueError:
            continue
        raise AssertionError("corruption accepted")
    print("RKNS single-stage pack selftest PASS")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("source", type=Path, nargs="?")
    p.add_argument("output", type=Path, nargs="?")
    p.add_argument("--selftest", action="store_true")
    a = p.parse_args()
    if a.selftest:
        selftest()
        return
    if a.source is None or a.output is None:
        p.error("source and output required")
    if a.source.resolve() == a.output.resolve():
        raise ValueError("refuse to overwrite input")
    raw = a.source.read_bytes()
    blob = build(raw)
    a.output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=a.output.parent) as td:
        tmp = Path(td)/"idbloader.img"
        tmp.write_bytes(blob)
        verify(tmp.read_bytes(), raw)
        os.replace(tmp, a.output)
    n = len(blob)//SECTOR
    print(f"RKNS: {a.output}, {len(blob)} bytes, {n} sectors, LBA {LBA}..{LBA+n-1}")
    print(f"SHA256: {sha(blob).hex()}")
    print("Offline format/hash verified; actual BootROM eMMC boot requires board test.")


if __name__ == "__main__":
    main()

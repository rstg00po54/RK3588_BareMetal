#!/usr/bin/env python3
"""固定四扇区实验：先保存原始数据与 CID，再测试 CMD24/CMD25 并恢复。"""
import argparse
import hashlib
import importlib.util
import json
import os
import pathlib
import struct
import zlib

import usb.util

spec = importlib.util.spec_from_file_location("hotload", pathlib.Path(__file__).with_name("hotload-ddr.py"))
hot = importlib.util.module_from_spec(spec)
spec.loader.exec_module(hot)

def save_new(path, data):
    with path.open("xb") as f:
        f.write(data)
        f.flush()
        os.fsync(f.fileno())
    fd = os.open(path.parent, os.O_RDONLY)
    try:
        os.fsync(fd)
    finally:
        os.close(fd)

def read(t, lba, count):
    return t.command(0x14, struct.pack(">BIBHB", 0, lba, 0, count, 0),
                     read=count * 512, cdb_len=10)

def write(t, lba, data):
    count = len(data) // 512
    if count not in (1, 4) or len(data) != count * 512:
        raise ValueError("invalid test length")
    for n in range(count):
        t.command(0xd9, struct.pack("<I", n), payload=data[n*512:(n+1)*512])
    t.command(0xda, struct.pack("<III", lba, count, zlib.crc32(data)))
    if read(t, lba, count) != data:
        raise RuntimeError("host readback mismatch")
    print(f"write/readback pass: LBA {lba}, {count} sectors", flush=True)

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--lba", type=int, required=True)
    p.add_argument("--backup", type=pathlib.Path, required=True)
    p.add_argument("--restore", action="store_true")
    p.add_argument("--yes", action="store_true", help="explicitly authorize real eMMC writes")
    a = p.parse_args()
    if not a.yes or not 65536 <= a.lba <= 0xfffffffb:
        p.error("explicit --yes and LBA >=65536 required")
    meta = a.backup.with_name(a.backup.name + ".json")
    dev = hot.find_loader()
    usb.util.claim_interface(dev, 0)
    try:
        t = hot.Transport(dev)
        magic, lba, count, *cid = struct.unpack("<7I", t.command(0xdb, read=28))
        if (magic, lba, count) != (0x31545745, a.lba, 4):
            raise RuntimeError("wrong firmware or test window")
        if a.restore:
            original = a.backup.read_bytes()
            expected = json.loads(meta.read_text())
            if len(original) != 2048 or expected != {"lba": lba, "cid": cid, "sha256": hashlib.sha256(original).hexdigest()}:
                raise RuntimeError("backup / CID / LBA mismatch")
        else:
            if a.backup.exists() or meta.exists():
                raise RuntimeError("backup exists; use new path or --restore")
            original = read(t, lba, 4)
            save_new(a.backup, original)
            save_new(meta, json.dumps({"lba": lba, "cid": cid, "sha256": hashlib.sha256(original).hexdigest()}).encode())
            if a.backup.read_bytes() != original or read(t, lba, 4) != original:
                raise RuntimeError("backup verification failed")
            print(f"backup saved and verified: {a.backup}", flush=True)
            pattern = bytes(b ^ 0xa5 for b in original)
            print("CMD24 test", flush=True)
            write(t, lba, pattern[:512])
            print("CMD25 test", flush=True)
            write(t, lba, pattern)
        print("restore original four sectors", flush=True)
        write(t, lba, original)
        print("original data restored and verified", flush=True)
    finally:
        try:
            usb.util.release_interface(dev, 0)
        finally:
            usb.util.dispose_resources(dev)

if __name__ == "__main__":
    try:
        main()
    except Exception as exc:
        raise SystemExit(f"write test stopped: {exc}; if any write was attempted, keep backup and restore after cold restart")

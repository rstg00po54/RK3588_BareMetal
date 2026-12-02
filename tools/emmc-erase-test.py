#!/usr/bin/env python3
"""查询/备份/显式擦除一组 eMMC 用户区扇区。绝不整盘擦除。"""
import argparse
import hashlib
import importlib.util
import json
import os
import pathlib
import struct
import time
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
    result = bytearray()
    for offset in range(0, count, 128):
        n = min(128, count - offset)
        result.extend(t.command(0x14, struct.pack(">BIBHB", 0, lba+offset, 0, n, 0),
                                read=n*512, cdb_len=10))
    return bytes(result)

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--info", action="store_true")
    p.add_argument("--lba", type=int)
    p.add_argument("--backup", type=pathlib.Path)
    p.add_argument("--erase", action="store_true")
    p.add_argument("--yes", action="store_true")
    a = p.parse_args()
    if not a.info and (a.lba is None or a.backup is None):
        p.error("require --info or --lba and --backup")
    if a.erase and (a.info or not a.yes):
        p.error("--erase requires --yes, --lba and --backup")
    dev = hot.find_loader()
    usb.util.claim_interface(dev, 0)
    try:
        t = hot.Transport(dev)
        magic, lba, count, capacity, *cid = struct.unpack("<8I", t.command(0xdc, read=32))
        if magic != 0x31524545:
            raise RuntimeError("unexpected erase firmware")
        print(f"CID={cid}; capacity={capacity}; erase LBA={lba}; count={count}; bytes={count*512}", flush=True)
        if not count:
            print("Erase unavailable: geometry/window invalid; check UART", flush=True)
            if a.info:
                return
            raise RuntimeError("erase disabled")
        if count > 65535 or lba % count or lba+count > capacity:
            raise RuntimeError("invalid erase geometry")
        if a.info:
            return
        if a.lba != lba:
            raise RuntimeError("wrong configured LBA")
        meta = a.backup.with_name(a.backup.name + ".json")
        expected = {"cid": cid, "lba": lba, "count": count, "capacity": capacity}
        if a.erase:
            original = a.backup.read_bytes()
            expected["sha256"] = hashlib.sha256(original).hexdigest()
            if len(original) != count*512 or json.loads(meta.read_text()) != expected:
                raise RuntimeError("backup metadata/CID/hash mismatch")
            if read(t, lba, count) != original:
                raise RuntimeError("current data differs from backup; no erase")
            print("backup and live range verified; sending one ERASE_LBA", flush=True)
            # CMD38 may remain busy much longer than normal USB requests.
            t.tag += 1
            cdb = (bytes([0x25])+struct.pack(">BIBHB",0,lba,0,count,0)).ljust(16,b"\0")
            cbw = struct.pack("<IIIBBB16s",0x43425355,t.tag,0,0,0,10,cdb)
            start = time.monotonic()
            if dev.write(1,cbw,timeout=5000) != 31:
                raise RuntimeError("short erase CBW")
            csw = bytes(dev.read(0x81,13,timeout=120000))
            if len(csw)!=13 or struct.unpack("<IIIB",csw)!=(0x53425355,t.tag,0,0):
                raise RuntimeError("erase CSW failed")
            print(f"erase command completed in {time.monotonic()-start:.3f}s",flush=True)
            data = read(t,lba,count)
            print(f"readback: SHA256={hashlib.sha256(data).hexdigest()}, all-00={not any(data)}, all-ff={all(b==255 for b in data)}, changed={data!=original}",flush=True)
        else:
            if a.backup.exists() or meta.exists():
                raise RuntimeError("backup exists; never overwrite")
            original = read(t,lba,count)
            if read(t,lba,count) != original:
                raise RuntimeError("two reads differ")
            expected["sha256"] = hashlib.sha256(original).hexdigest()
            save_new(a.backup,original)
            save_new(meta,json.dumps(expected).encode())
            if a.backup.read_bytes() != original:
                raise RuntimeError("backup verification failed")
            print(f"backup saved: {a.backup}; SHA256={expected['sha256']}",flush=True)
    finally:
        try:
            usb.util.release_interface(dev,0)
        finally:
            usb.util.dispose_resources(dev)

if __name__ == "__main__":
    try:
        main()
    except Exception as exc:
        raise SystemExit(f"erase test stopped: {exc}; if erase was sent, preserve backup and do not retry automatically")

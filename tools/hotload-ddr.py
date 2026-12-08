#!/usr/bin/env python3
"""V9 开发用 DDR 热加载；仅发送原始 CODE472，不发送 boot_merger 镜像。"""
import argparse
import pathlib
import struct
import sys
import zlib

import usb.core
import usb.util

CHUNK = 512
MAX_SIZE = 65536
BASE = 0x05000000


def find_loader():
    # Shared pid.codes private-test ID; not a unique production allocation.
    devices = [d for d in usb.core.find(find_all=True, idVendor=0x1209,
                                       idProduct=0x000f)
               if d.bcdDevice >= 0x1101]
    if len(devices) != 1:
        raise RuntimeError(f"expected one V9+ loader, found {len(devices)}")
    dev = devices[0]
    cfg = dev.get_active_configuration()
    intf = cfg[(0, 0)]
    if (intf.bInterfaceClass, intf.bInterfaceSubClass,
            intf.bInterfaceProtocol) != (0xff, 6, 5):
        raise RuntimeError("unexpected interface")
    if {e.bEndpointAddress for e in intf} != {1, 0x81}:
        raise RuntimeError("unexpected endpoints")
    return dev


class Transport:
    def __init__(self, dev):
        self.dev = dev
        self.tag = 0

    def command(self, op, args=b"", payload=b"", read=0, cdb_len=16):
        if not 1 <= cdb_len <= 16 or len(args) >= cdb_len or (payload and read):
            raise ValueError("invalid arguments")
        self.tag += 1
        cdb = (bytes([op]) + args).ljust(16, b"\0")
        cbw = struct.pack("<IIIBBB16s", 0x43425355, self.tag,
                          read or len(payload), 0x80 if read else 0,
                          0, cdb_len, cdb)
        if self.dev.write(1, cbw, timeout=5000) != 31:
            raise RuntimeError("short CBW")
        if payload and self.dev.write(1, payload, timeout=5000) != len(payload):
            raise RuntimeError("short upload")
        data = bytes(self.dev.read(0x81, read, timeout=5000)) if read else b""
        csw = bytes(self.dev.read(0x81, 13, timeout=5000))
        if len(csw) != 13:
            raise RuntimeError("short CSW")
        sig, tag, residue, status = struct.unpack("<IIIB", csw)
        if sig != 0x53425355 or tag != self.tag or residue or status or len(data) != read:
            raise RuntimeError(f"command {op:02x} failed: {csw.hex()}")
        return data

    def status(self):
        return struct.unpack("<5I", self.command(0xd4, read=20))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", nargs="?", type=pathlib.Path)
    parser.add_argument("--run", action="store_true", help="verify then explicitly jump")
    parser.add_argument("--status", action="store_true")
    args = parser.parse_args()
    if args.status:
        if args.image or args.run:
            parser.error("--status cannot be combined with upload/run")
    elif args.image is None:
        parser.error("provide raw CODE472 code472.bin")
    raw = None
    if args.image:
        raw = args.image.read_bytes()
        if not 4 <= len(raw) <= MAX_SIZE or len(raw) % 4:
            raise RuntimeError("raw image must be 4-byte aligned and at most 64 KiB")
        # 现有入口的首指令为 msr daifset,#0xf；拒绝误传 boot_merger 容器。
        if raw[:4] != bytes.fromhex("df4f03d5"):
            raise RuntimeError("not the expected raw CODE472 entry; do not upload packed loader")
        raw += b"\0" * ((-len(raw)) % CHUNK)
    dev = find_loader()
    usb.util.claim_interface(dev, 0)
    try:
        t = Transport(dev)
        state, size, done, crc, base = t.status()
        if base != BASE:
            raise RuntimeError("unexpected upload slot")
        if args.status:
            print(f"state={state} size={size} received={done} crc32={crc:08x} base={base:#x}")
            return
        crc = zlib.crc32(raw) & 0xffffffff
        t.command(0xd0, struct.pack("<II", len(raw), crc))
        for offset in range(0, len(raw), CHUNK):
            t.command(0xd1, struct.pack("<I", offset), raw[offset:offset + CHUNK])
        t.command(0xd2)
        if t.status() != (2, len(raw), len(raw), crc, BASE):
            raise RuntimeError("verified status mismatch")
        print(f"upload crc32 pass: {len(raw)} bytes, {crc:08x}, slot {BASE:#x}", flush=True)
        if args.run:
            t.command(0xd3)
            print("run acknowledged; check UART and wait for USB re-enumeration", flush=True)
        else:
            print("staged only; use --run with the image to upload and execute")
    finally:
        try:
            usb.util.release_interface(dev, 0)
        except usb.core.USBError:
            pass
        usb.util.dispose_resources(dev)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, RuntimeError, usb.core.USBError) as exc:
        print(f"hotload: {exc}", file=sys.stderr)
        sys.exit(1)

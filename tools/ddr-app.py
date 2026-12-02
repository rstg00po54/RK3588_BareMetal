#!/usr/bin/env python3
"""下载独立 DDR 应用，不替换常驻 Loader。"""
import argparse
import importlib.util
import pathlib
import struct
import sys
import zlib

spec = importlib.util.spec_from_file_location("hotload", pathlib.Path(__file__).with_name("hotload-ddr.py"))
hotload = importlib.util.module_from_spec(spec)
spec.loader.exec_module(hotload)

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("image", type=pathlib.Path)
    p.add_argument("--run", action="store_true")
    args = p.parse_args()
    raw = args.image.read_bytes()
    if not 20 <= len(raw) <= hotload.MAX_SIZE or len(raw) % 4:
        raise RuntimeError("invalid app size")
    magic, abi, entry, kind = struct.unpack_from("<4I", raw)
    if (magic, abi, entry) != (0x31504144, 1, 16) or kind not in (0, 1, 2):
        raise RuntimeError("invalid DAP1 header")
    raw += bytes((-len(raw)) % hotload.CHUNK)
    crc = zlib.crc32(raw) & 0xffffffff
    dev = hotload.find_loader()
    if dev.bcdDevice < 0x1100:
        raise RuntimeError("resident loader v11 required")
    hotload.usb.util.claim_interface(dev, 0)
    try:
        t = hotload.Transport(dev)
        t.command(0xd0, struct.pack("<II", len(raw), crc))
        for offset in range(0, len(raw), hotload.CHUNK):
            t.command(0xd1, struct.pack("<I", offset), raw[offset:offset+hotload.CHUNK])
        t.command(0xd2)
        if t.status() != (2, len(raw), len(raw), crc, hotload.BASE):
            raise RuntimeError("upload verification mismatch")
        t.command(0xd5, struct.pack("<I", kind))
        name = ("app", "mipi", "emmc")[kind]
        print(f"installed {name}: {len(raw)} bytes, crc32={crc:08x}", flush=True)
        if args.run:
            t.command(0xd6, struct.pack("<I", kind))
            print("run acknowledged; check UART for application result; wait for shell prompt", flush=True)
        else:
            print(f"UART shell: run {name}", flush=True)
    finally:
        try:
            hotload.usb.util.release_interface(dev, 0)
        except hotload.usb.core.USBError:
            pass
        hotload.usb.util.dispose_resources(dev)

if __name__ == "__main__":
    try:
        main()
    except (RuntimeError, ValueError, OSError, hotload.usb.core.USBError) as exc:
        print(f"ddr-app: {exc}", file=sys.stderr)
        sys.exit(1)

#!/usr/bin/env python3
"""Offline RLB1 payload at user-area LBA2048; not a BootROM IDB."""
import argparse
from pathlib import Path
import struct
import zlib

def build(raw, limit=65536):
    if limit < 512 or limit % 512:
        raise ValueError("invalid slot limit")
    if not 4 <= len(raw) <= limit or len(raw)%4 or raw[:4]!=bytes.fromhex("df4f03d5"):
        raise ValueError("invalid CODE472")
    payload=raw+bytes((-len(raw))%512)
    hdr=struct.pack("<5I",0x31424c52,1,len(payload),zlib.crc32(payload),0xd5034fdf)
    hdr+=struct.pack("<I",zlib.crc32(hdr))
    return hdr.ljust(512,b"\0")+payload

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("source",type=Path)
    p.add_argument("output",type=Path)
    p.add_argument("--limit", type=int, default=65536)
    a=p.parse_args()
    if a.source.resolve()==a.output.resolve():
        raise ValueError("refuse to overwrite input")
    data=build(a.source.read_bytes(), a.limit)
    a.output.write_bytes(data)
    print(f"RLB1: {len(data)} bytes; {len(data)//512} sectors at LBA2048")

if __name__=="__main__":
    main()

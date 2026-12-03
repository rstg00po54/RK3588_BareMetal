#!/usr/bin/env python3
"""只读迁移预检：检查新旧启动镜像以及从 LBA0 开始的原始备份。
不连接 USB、不写盘、不自动判断任意分区布局是否可覆盖。
仅接受本项目已知的无 MBR 分区、无主 GPT 的实验卡布局。
"""
import argparse
import hashlib
import struct
import zlib
from pathlib import Path

SECTOR = 512
IDB_LBA = 64
SLOT_LBA = 2048
LEGACY_SECTORS = 129
SLOT_END = 65536

def u32(b, off):
    return struct.unpack_from("<I", b, off)[0]

def sha(b):
    return hashlib.sha256(b).digest()

def idb_span(b):
    if len(b) < 2048 or b[:4] != b"RKNS" or u32(b, 12) != 1:
        raise ValueError("IDB 非已知 RKNS 单阶段格式")
    offset, sectors, addr, flags, counter = struct.unpack_from("<HHIII", b, 0x78)
    n = offset + sectors
    if offset != 4 or not sectors or any((addr, flags, counter)) or n > SLOT_LBA-IDB_LBA:
        raise ValueError("IDB 单阶段边界不合法")
    if len(b) < n*SECTOR or sha(b[:0x600]) != b[0x600:0x620] or sha(b[2048:n*SECTOR]) != b[0x90:0xb0]:
        raise ValueError("IDB SHA256 校验失败")
    return n

def slot_span(b):
    if len(b) < SECTOR or b[:4] != b"RLB1" or u32(b, 4) != 1 or u32(b, 16) != 0xd5034fdf:
        raise ValueError("RLB1 头无效")
    size = u32(b, 8)
    if size < SECTOR or size % SECTOR or size > (SLOT_END-SLOT_LBA-1)*SECTOR:
        raise ValueError("RLB1 长度无效")
    if len(b) < SECTOR+size or u32(b, 20) != zlib.crc32(b[:20]) or u32(b, 12) != zlib.crc32(b[SECTOR:SECTOR+size]) or u32(b, SECTOR) != 0xd5034fdf:
        raise ValueError("RLB1 CRC32/入口校验失败")
    return 1+size//SECTOR

def erased(b):
    return all(x == 0 for x in b) or all(x == 255 for x in b)

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("idb", type=Path)
    p.add_argument("payload", type=Path)
    p.add_argument("--backup", type=Path, help="从 LBA0 开始的原始备份")
    a = p.parse_args()
    ni, ns = a.idb.read_bytes(), a.payload.read_bytes()
    i, s = idb_span(ni), slot_span(ns)
    if len(ni) != i*SECTOR or len(ns) != s*SECTOR:
        raise ValueError("新镜像包含额外数据")
    needed = max(IDB_LBA+i, SLOT_LBA+max(s, LEGACY_SECTORS))
    print(f"新 IDB: LBA {IDB_LBA}..{IDB_LBA+i-1} ({i} sectors)")
    print(f"新 CODE472: LBA {SLOT_LBA}..{SLOT_LBA+s-1} ({s} sectors)")
    print(f"至少备份 LBA0 起 {needed} 扇区；建议完整低地址保留区 65536 扇区（32 MiB）")
    if a.backup is None:
        print("仅镜像格式通过，尚未检查实际 eMMC。")
        return
    b = a.backup.read_bytes()
    if len(b)%SECTOR or len(b)<needed*SECTOR:
        raise ValueError("备份不足，禁止迁移")
    # Conservative check: refuse any nonzero MBR entry, not only valid signature.
    if any(b[446:510]) or b[SECTOR:SECTOR+8] == b"EFI PART":
        raise ValueError("存在 MBR 分区项或 GPT；需人工审查，禁止自动迁移")
    oi = idb_span(b[IDB_LBA*SECTOR:])
    os = slot_span(b[SLOT_LBA*SECTOR:])
    if len(b)<max(IDB_LBA+oi,SLOT_LBA+os)*SECTOR:
        raise ValueError("旧镜像备份不完整")
    for start, end in ((IDB_LBA+oi,IDB_LBA+i),
                       (SLOT_LBA+max(os,LEGACY_SECTORS),SLOT_LBA+s)):
        if end>start and not erased(b[start*SECTOR:end*SECTOR]):
            raise ValueError(f"扩展范围 LBA {start}..{end-1} 非全0或全FF，禁止覆盖")
    print(f"旧 IDB: {oi} sectors；旧 RLB1: {os} sectors")
    print(f"备份 SHA256: {sha(b).hex()}")
    print("迁移预检 PASS（仅已知实验布局；不证明无隐藏数据或掉电安全）")

if __name__ == "__main__":
    main()

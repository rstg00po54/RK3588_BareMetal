#!/usr/bin/env python3
"""只读 USBPlug v1.11 静态检查：版本、直接分支、字符串和存储函数表。"""
import argparse
import hashlib
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DEFAULT = ROOT / "reference/rkbin/bin/rk35/rk3588_usbplug_v1.11.bin"
BASE = 0x03000800
EXPECTED = "ee5f227208788f334c11905824d8d44ed92c8b72"

def sx(n, bits):
    return n - (1 << bits) if n & (1 << (bits - 1)) else n

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", nargs="?", type=Path, default=DEFAULT)
    args = parser.parse_args()
    data = args.image.read_bytes()
    git_blob = hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest()
    if len(data) != 90268 or git_blob != EXPECTED:
        raise SystemExit("固件与已分析的 USBPlug v1.11 不一致")
    def u32(i):
        return struct.unpack_from("<I", data, i)[0]
    def u64(i):
        return struct.unpack_from("<Q", data, i)[0]
    def string(i):
        return data[i:data.index(b"\0", i)].decode("ascii", errors="replace").strip()
    def branch(i):
        x = u32(i)
        if x >> 26 not in (5, 0x25):
            return None
        return i + 4 * sx(x & 0x3ffffff, 26)
    print("Git blob:", git_blob, "bytes:", len(data))
    print("入口:", hex(branch(0)), "末尾:", hex(u32(0x16098)))
    print("主体主函数:")
    for i in range(0x51fc, 0x5254, 4):
        if u32(i) >> 26 == 0x25:
            t = branch(i)
            print(f"  {i:#07x} BL {t:#07x} (运行时 {BASE+t:#010x})")
    print("设备分发表:")
    for i in range(3):
        print(f"  index {i}: {u64(0x14e50 + 8*i):#010x}")
    print("eMMC 函数表:")
    for i in range(5):
        t = u64(0x14e28 + 8*i)
        print(f"  +{8*i:#04x}: {t:#010x}, 文件偏移 {t-BASE:#07x}")
    print("关键日志及交叉引用:")
    targets = [0x131df,0x13206,0x1321e,0x1323e,0x13a19,0x13a25,
               0x13b98,0x13de8,0x1485a,0x14893,0x148aa,0x148bb,
               0x13801,0x13678,0x1369a,0x143aa,0x14396]
    for dest in targets:
        refs = set()
        for i in range(0x800, 0x13100, 4):
            x = u32(i)
            if x & 0x9f000000 != 0x90000000:
                continue
            reg = x & 31
            imm = sx(((x >> 5) & 0x7ffff)*4 + ((x >> 29)&3), 21)
            page = ((i+BASE)//4096)*4096 + imm*4096
            for j in range(i+4, i+33, 4):
                y = u32(j)
                if y & 0xff000000 == 0x91000000 and (y>>5)&31 == reg:
                    p = page + ((y>>10)&4095)*(4096 if y&(1<<22) else 1) - BASE
                    if p == dest:
                        refs.add(j)
        print(f"  {dest:#07x}: {string(dest)}")
        print("    ADD 引用候选:", ", ".join(hex(x) for x in sorted(refs)))
    print("提示：字符串交叉引用是静态候选，不代表已证明完整函数边界或动态路径。")

if __name__ == "__main__":
    main()

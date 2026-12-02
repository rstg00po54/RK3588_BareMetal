#!/usr/bin/env python3
"""Offline boot_merger wrapper: produce a RAM-only RKBOOT CODE471 container.
No USB, no flash. Keep vendor-generated UsbHead, remove all CODE472/loader
entries, and recompute the Rockchip non-reflected CRC32 (poly=0x04c10db7, init=0, xorout=0).
"""
import argparse
import configparser
import os
from pathlib import Path
import struct
import subprocess
import tempfile


def crc32_rk(data):
    crc = 0
    for byte in data:
        crc ^= byte << 24
        for _ in range(8):
            crc = ((crc << 1) ^ (0x04c10db7 if crc & 0x80000000 else 0)) & 0xffffffff
    return crc


def entries471(blob, raw):
    if not 4 <= len(raw) <= 65536 or len(raw) % 4:
        raise ValueError('invalid word-aligned SRAM image')
    if len(blob) < 106 or blob[:4] not in (b'BOOT', b'LDR '):
        raise ValueError('invalid RKBOOT magic')
    calculated = crc32_rk(blob[:-4])
    stored, = struct.unpack_from('<I', blob, len(blob)-4)
    if calculated != stored:
        raise ValueError(f'RKBOOT CRC mismatch: stored=0x{stored:08x}, calculated=0x{calculated:08x}, size={len(blob)}')
    header, = struct.unpack_from('<H', blob, 4)
    count, off, stride = struct.unpack_from('<BIB', blob, 25)
    end = off + count * stride
    if not (count == 2 and 102 <= header <= off and stride >= 57 and end <= len(blob)-4):
        raise ValueError('expected exactly UsbHead + SRAM CODE471')
    if blob[43] == ord('S') or not blob[44]:
        raise ValueError('signed/encrypted container not supported')
    entries = []
    for j in range(count):
        pos = off+j*stride
        kind, = struct.unpack_from('<I', blob, pos+1)
        name = blob[pos+5:pos+45].decode('utf-16le').split('\0', 1)[0]
        start, size, delay = struct.unpack_from('<III', blob, pos+45)
        if kind != 1 or start < end or not 4 <= size <= 65536 or size % 4 or start+size > len(blob)-4 or delay > 10000:
            raise ValueError('invalid CODE471 entry')
        entries.append((name, start, size, delay, blob[start:start+size]))
    head, image = entries
    if head[0].lower() != 'usbhead' or head[2] != 2048 or head[1]+head[2] > image[1]:
        raise ValueError('unexpected UsbHead shape/overlap')
    if image[0].lower() != 'sram' or not image[4].startswith(raw) or any(image[4][len(raw):]):
        raise ValueError('CODE471 is not exact SRAM payload plus zero padding')
    return end, entries


def code471_only(blob, raw):
    end, entries = entries471(blob, raw)
    # Keep the original header, offsets, and two CODE471 descriptors.
    # Remove all other table entries and payloads, not just their counts.
    out = bytearray(entries[-1][1]+entries[-1][2])
    out[:end] = blob[:end]
    out[31:43] = bytes(12)  # CODE472 and loader counts, offsets, strides
    for _, start, size, _, payload in entries:
        out[start:start+size] = payload
    out += struct.pack('<I', crc32_rk(out))
    _, result = entries471(out, raw)
    if any(out[31:43]) or result != entries:
        raise ValueError('CODE471-only verification failed')
    return bytes(out)


def pack(raw_path, output, root):
    raw = raw_path.read_bytes()
    if not 4 <= len(raw) <= 65536 or len(raw) % 4:
        raise ValueError('invalid SRAM image')
    rk = root/'reference/rkbin'
    ini = configparser.ConfigParser(interpolation=None)
    ini.optionxform = str
    with (rk/'RKBOOT/RK3588MINIALL.ini').open() as f:
        ini.read_file(f)
    if ini['CHIP_NAME']['NAME'] != 'RK3588' or ini['CODE471_OPTION']['NUM'] != '1' or ini['CODE472_OPTION']['NUM'] != '1' or ini['LOADER_OPTION']['NUM'] != '2' or ini['FLAG']['471_RC4_OFF'].lower() != 'true' or ini['FLAG']['RC4_OFF'].lower() != 'true':
        raise ValueError('unexpected RK3588 merger template')
    output.parent.mkdir(parents=True, exist_ok=True)
    # All four code paths point to our SRAM image even in the temporary
    # merger output. Only the final CODE471-only output is published.
    with tempfile.TemporaryDirectory(prefix='direct-pack-', dir=output.parent) as td:
        td = Path(td).resolve()
        sram, conf, merged = td/'sram.bin', td/'direct.ini', td/'merged.bin'
        sram.write_bytes(raw)
        rel = lambda p: os.path.relpath(p, rk)
        for section, key in [('CODE471_OPTION','Path1'), ('CODE472_OPTION','Path1'), ('LOADER_OPTION','FlashData'), ('LOADER_OPTION','FlashBoot')]:
            ini[section][key] = rel(sram)
        ini['OUTPUT']['PATH'] = rel(merged)
        with conf.open('w') as f:
            ini.write(f, space_around_delimiters=False)
        subprocess.run([str(rk/'tools/boot_merger'), rel(conf)], cwd=rk, check=True)
        result = code471_only(merged.read_bytes(), raw)
        tmp = td/'verified.bin'
        tmp.write_bytes(result)
        os.replace(tmp, output)
    print(f'CODE471-only: {output} ({len(result)} bytes); CODE472=0, loader=0')
    print('Offline package verified. Use db only; UART determines test result.')


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('raw', type=Path)
    p.add_argument('output', type=Path)
    a = p.parse_args()
    pack(a.raw.resolve(), a.output.resolve(), Path(__file__).resolve().parents[1])


if __name__ == '__main__':
    main()

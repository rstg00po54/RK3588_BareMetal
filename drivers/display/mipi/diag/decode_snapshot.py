#!/usr/bin/env python3
"""Decode a complete read-only MIPI CODE472 UART snapshot; no device access."""
import argparse
import re
from pathlib import Path

PLL = {'GPLL': (0xfd7c01c0, 2), 'CPLL': (0xfd7c01a0, 8),
       'V0PLL': (0xfd7c0160, 4), 'AUPLL': (0xfd7c0180, 6)}
BASE = [0xfd8d8150, 0xfd8d8290, 0xfd8d81f8, 0xfd8d810c, 0xfd8d8118,
        0xfd8d8120, 0xfd7c08d4, 0xfd7c08d0, 0xfd7c0804, 0xfd7c080c,
        0xfd7c0810, 0xfd7f0810, 0xfd7f0338, 0xfd7c04c8, 0xfd7c04cc,
        0xfd7c0ad4, 0xfd7c0a0c, 0xfd7c0a10, 0xfd7f0a10, 0xfd8d81f0,
        0xfd7c0280]
EXPECTED = set(BASE + [a + o for a, _ in PLL.values() for o in (0, 4, 8, 24)])


def parse(text):
    start = text.rfind('[MIPI-CODE472] PC=0x')
    if start < 0:
        raise ValueError('missing CODE472 start marker')
    body = text[start:]
    end = body.find('[MIPI-CODE472] END; no display writes')
    if end < 0:
        raise ValueError('incomplete snapshot: END missing; inspect last UART line')
    regs = {}
    for a, v in re.findall(r'^\s*([0-9a-fA-F]{8})\s*=\s*([0-9a-fA-F]{8})\s*$', body[:end], re.M):
        a, v = int(a, 16), int(v, 16)
        if a in regs:
            raise ValueError(f'duplicate register {a:08x}')
        regs[a] = v
    missing = EXPECTED - regs.keys()
    if missing:
        raise ValueError('missing registers: ' + ', '.join(f'{a:08x}' for a in sorted(missing)))
    return regs


def pll_rate(r, base, shift):
    a, b, c, lock = (r[base + i] for i in (0, 4, 8, 24))
    if (r[0xfd7c0280] >> shift) & 3 != 1 or b & (1 << 13) or not lock & (1 << 15):
        return None
    m, p, s, k = a & 1023, b & 63, (b >> 6) & 7, c & 65535
    if k >= 32768:
        k -= 65536
    n, d = 24000000 * (m * 65536 + k), p * 65536 * (1 << s)
    if not m or not d or n <= 0 or n % d or n // d > 0xffffffff:
        return None
    return n // d


def report(r):
    rates = {name: pll_rate(r, *desc) for name, desc in PLL.items()}
    rates['SPLL'] = None
    out = [f'{name}: {hz} Hz' if hz is not None else f'{name}: unavailable' for name, hz in rates.items()]
    bus = (1 << 13) | (1 << 14)
    for port in (0, 1):
        phy = r[0xfd7c0a10 if port else 0xfd7c0a0c]
        phygate = r[0xfd7c0810 if port else 0xfd7c080c]
        bit = 3 if port else 14
        host = (1 << (4 + port)) | (1 << (6 + port))
        sel = r[0xfd7c04c8 + 4 * port]
        parent = ('GPLL', 'CPLL', 'V0PLL', 'SPLL')[(sel >> 7) & 3]
        divisor = (sel & 127) + 1
        freq = rates[parent]
        sys = freq // divisor if freq and freq % divisor == 0 else None
        checks = [
            ('VOP_DOMAIN', r[0xfd8d8150] & 2 or not r[0xfd8d8290] & (1 << 16)),
            ('VOP_MEMORY', r[0xfd8d81f8] & (1 << 25)),
            ('BUS_IDLE', (r[0xfd8d810c] | r[0xfd8d8118] | r[0xfd8d8120]) & bus),
            ('ROOT_CLOCK', r[0xfd7c08d0] & 0x30f or r[0xfd7c0804] & 2),
            ('HOST_CLOCK', r[0xfd7c08d4] & host),
            ('PHY_CLOCK', phygate & (1 << bit)),
            ('REF_CLOCK', r[0xfd7f0810] & 8 or r[0xfd7f0338] & 0x1ff),
            ('HOST_SYS_RATE', not sys or sys % 40000000 or sys // 40000000 > 31),
            ('HOST_RESET', r[0xfd7c0ad4] & host),
            ('PHY_APB_GRF_RESET', phy & (3 << bit)),
            ('PHY_DIGITAL_RESET', phy & (1 << (0 if port else 11))),
        ]
        blockers = [name for name, bad in checks if bad]
        out.append(f'DSI{port}: {parent}/{divisor}, SYS={sys if sys is not None else "unknown"} Hz')
        out.append('  blockers: ' + (', '.join(blockers) if blockers else 'none in snapshot checks'))
    out.append('Read-only snapshot only; not authorization to write display registers.')
    return '\n'.join(out)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('log', type=Path)
    args = p.parse_args()
    try:
        print(report(parse(args.log.read_text(errors='replace'))))
    except (OSError, ValueError) as e:
        p.exit(1, f'ERROR: {e}\n')


if __name__ == '__main__':
    main()

#!/usr/bin/env python3
"""Reproduce the observed-address policy from the two native mock runs.
Never executes a physical memory backend. Default checks, --write regenerates.
"""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
d = root / 'boot/ddr_cold'
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--write', action='store_true')
args = parser.parse_args()
source = (d / 'test_main528_flow.c').read_text()

def replace_once(old, new):
    global source
    if source.count(old) != 1:
        raise RuntimeError('trace instrumentation anchor changed: ' + old)
    source = source.replace(old, new)

replace_once('struct mock*m=ctx;uint32_t v=get(m,a);',
             'struct mock*m=ctx;uint32_t v=get(m,a);\n if(!m->quiet)fprintf(stderr,"A %u R %08" PRIxPTR "\\n",m->gates,a);')
replace_once('if(!m->quiet)printf("%08" PRIxPTR " %08" PRIx32 "\\n",a,v);',
             'if(!m->quiet){printf("%08" PRIxPTR " %08" PRIx32 "\\n",a,v);fprintf(stderr,"A %u W %08" PRIxPTR "\\n",m->gates,a);}')
names = next(line.split(':=', 1)[1].split() for line in (root / 'boot/ddr528-dry.mk').read_text().splitlines() if line.startswith('NAMES :='))
names.remove('test_main528_flow')
policy = {}
with tempfile.TemporaryDirectory(prefix='ddr528-policy-') as tmp:
    src = Path(tmp) / 'trace.c'
    exe = Path(tmp) / 'trace'
    src.write_text(source)
    subprocess.run([os.environ.get('HOST_CC', 'cc'), '-O2', '-std=c11', '-Wall', '-Wextra', '-Werror', '-I'+str(d), *[str(d / (n+'.c')) for n in names], str(src), '-o', str(exe)], check=True)
    for model in (0, 1):
        p = subprocess.run([str(exe), str(model)], text=True, capture_output=True, check=True)
        if len(p.stdout.splitlines()) != 7692:
            raise RuntimeError('unexpected write count')
        for line in p.stderr.splitlines():
            if not line.startswith('A '):
                continue
            _, slot, kind, addr = line.split()
            slot, addr = int(slot), int(addr, 16)
            if not 1 <= slot <= 14 or kind not in ('R', 'W') or addr & 3 or addr > 0xffffffff:
                raise RuntimeError('unexpected trace event: ' + line)
            policy.setdefault(addr, [0, 0])[kind == 'W'] |= 1 << (slot-1)
spans = []
for addr, masks in sorted(policy.items()):
    if spans and spans[-1][1]+4 == addr and spans[-1][2:] == masks:
        spans[-1][1] = addr
    else:
        spans.append([addr, addr, *masks])
content = '/* Generated from the union of two complete native mock traces.\n * Observed addresses only; not proof of physical register permissions. */\n'
content += ''.join(f'{{0x{a:08x}U,0x{z:08x}U,0x{r:04x}U,0x{w:04x}U}},\n' for a,z,r,w in spans)
output = d / 'main528_access_table.inc'
if args.write:
    output.write_text(content)
else:
    if output.read_text() != content:
        raise SystemExit('policy differs: review the changed native trace before regenerating')
print(f'{len(policy)} unique addresses, {len(spans)} spans; '+('generated' if args.write else 'exact table match'))

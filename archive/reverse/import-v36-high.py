#!/usr/bin/env python3
"""Stage the exact user-supplied V36 sources in an isolated host-only tree.
No original binaries, build artifacts, USB, flash or physical backend.
"""
import argparse
import hashlib
from pathlib import Path, PurePosixPath
import shutil
import subprocess
import sys
import tempfile
import zipfile

SHA = '24df553d287ea933e3587828c57ec5bb56285fd8ad2ca467334d4171a8e34583'
ROOT = Path(__file__).resolve().parents[2]

def import_tree(archive):
    if hashlib.sha256(archive.read_bytes()).hexdigest() != SHA:
        raise ValueError('archive SHA256 mismatch; expected exact V36 reference')
    dest = ROOT/'out/ddr1848-model'
    if dest.exists():
        raise ValueError(f'{dest} exists; preserve or rename it before reimport')
    dest.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='.v36-', dir=dest.parent) as td:
        tree = Path(td)/'source'
        with zipfile.ZipFile(archive) as z:
            for info in z.infolist():
                p = PurePosixPath(info.filename)
                if info.is_dir():
                    continue
                if p.is_absolute() or '..' in p.parts or p.parts[0] != 'rk3588-ddr-recovery-v36':
                    raise ValueError('unexpected archive entry')
                r = PurePosixPath(*p.parts[1:])
                allowed = (len(r.parts)==1 and r.suffix in ('.py','.asm','.hex')) or (r.parts[:2]==('unified','src') and r.suffix in ('.c','.h','.inc')) or (r.parts[0]=='oracle' and r.suffix in ('.py','.asm','.hex','.c','.h','.inc','.csv','.txt'))
                if not allowed:
                    continue
                f = tree.joinpath(*r.parts)
                f.parent.mkdir(parents=True, exist_ok=True)
                f.write_bytes(z.read(info))
        src = tree/'unified/src'
        for name in ('vendor1848_prefix.c','vendor1848_prefix.h'):
            shutil.copyfile(ROOT/'src/drivers/ddr/vendor'/name, src/name)
        shutil.copyfile(ROOT/'src/drivers/ddr/tests/test_vendor1848_prefix.py',tree/'test_vendor1848_prefix.py')
        probe = src/'probe.c'
        s = probe.read_text()
        a = '  io->write(io->ctx,p+4,io->read(io->ctx,p+4)|0x20);'
        b = '  io->write(io->ctx,p+0x10,io->read(io->ctx,p+0x10)&~0x200U);'
        if s.count(a)!=1 or s.count(b)!=1:
            raise ValueError('unexpected V36 probe source')
        s = s.replace(a,'  /* v1.18 9fe4..9fec: no extra latch at 528 MHz. */\n  (void)p;\n#ifndef VENDOR1848_PREFIX\n'+a).replace(b,b+'\n#endif')
        probe.write_text(s)
        tree.rename(dest)
    return dest

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('archive',type=Path)
    p.add_argument('--stage-only',action='store_true',help='Stage sources without running host model tests')
    a = p.parse_args()
    tree = import_tree(a.archive)
    print(f'Imported host-only source: {tree}',flush=True)
    if a.stage_only:
        return
    for test in ('test_main_second.py','test_vendor1848_prefix.py'):
        subprocess.run([sys.executable,test],cwd=tree,check=True)

if __name__=='__main__':
    main()

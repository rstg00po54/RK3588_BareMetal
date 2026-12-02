#!/usr/bin/env python3
"""Check the exact model-derived permissions, using traces from combined.py."""
import ctypes as C
import pathlib
import subprocess
import sys
import tempfile
D=pathlib.Path(__file__).resolve().parent
x=set()
for k in range(4):
 for line in (pathlib.Path(sys.argv[1])/f'ddr1848-addr-{k}.txt').read_text().splitlines():
  op,a=line.split();assert op in ('R','W');x.add((int(a,16),int(op=='W')))
assert len(x)==1588
with tempfile.TemporaryDirectory() as td:
 so=pathlib.Path(td)/'access.so'
 subprocess.check_call(['gcc','-std=c11','-Os','-Wall','-Wextra','-Werror','-shared','-fPIC',str(D/'access.c'),'-o',str(so)])
 f=C.CDLL(str(so)).vendor1848_mmio_allowed;f.argtypes=[C.c_uint64,C.c_uint];f.restype=C.c_int
 assert all(f(a,w) for a,w in x)
 n=0
 for page in {a&~4095 for a,w in x}:
  for a in range(page,page+4096,4):
   for w in (0,1):
    assert f(a,w)==int((a,w) in x),(hex(a),w);n+=1
 for a,w in [(0,0),(0xff011000,1),(0xf7010015,0),(0x1f7010014,0),(0xf7010014,2),(0xfeb50000,1)]:
  assert not f(a,w)
 print('PASS',len(x),'unique direction/address pairs;',n,'page permission comparisons; 6 invalid cases')

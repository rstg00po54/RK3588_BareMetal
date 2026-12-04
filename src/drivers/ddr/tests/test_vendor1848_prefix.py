#!/usr/bin/env python3
"""Narrow native high-frequency prefix with the vendor's original H flags.
Scripted status only, no physical backend. Stop before 50bc/late/map."""
from test_prepare import *
exec((ROOT/'test_handoff_chain.py').read_text().split('\nwith tempfile.TemporaryDirectory() as tmp:')[0])
WS=0x800000; SIZE=0x3c00; HO=0x3440; RO=0x3550
class Prefix(C.Structure):_fields_=[('stage',U),('ch',U),('rc',C.c_int),('cold',ColdResult)]
class Board(PlatformBoard):
 def __init__(self,mem,k,warm=False):super().__init__(mem,8,k,False);self.entry=True;self.warm=warm
 def read(self,a,n=4):
  if self.entry and a==0xf7010014 and n==4:
   self.entry=False;v=int(self.warm);self.events.append(('R',a,v));return v
  if n==4:
   for ch in range(4):
    c=0xf7010000+ch*0x1000000
    if a==c+0x94 and self.raw(c+0x84)>>8==8:
     v=0x12;self.events.append(('R',a,v));return v
  return super().read(a,n)
with tempfile.TemporaryDirectory() as tmp:
 so=tmp+'/prefix.so';subprocess.check_call(['cc','-std=c11','-O2','-Wall','-Wextra','-Werror','-DVENDOR1848_PREFIX','-shared','-fPIC',*[str(p) for p in (ROOT/'unified/src').glob('*.c')],'-o',so]);lib=C.CDLL(so)
 lib.vendor1848_prefix.argtypes=[C.POINTER(Native),Q,U,C.POINTER(Prefix)]
 def run(k,warm=False,fault=None,dual=False):
  seed,*_=fixture4(k,False);m=Board({a:v for a,v in seed.mem.items() if a>=0xf0000000},k,warm);m.dual=dual;m.mr_fault=fault;s,io,d=mk(m);io.helper=HP();r=Prefix();w=WS+k*0x10000
  rc=lib.vendor1848_prefix(C.byref(s),w,SIZE,C.byref(r));return rc,r,m,w
 total=0
 for k in range(16):
  rc,r,m,w=run(k);assert rc==0 and r.stage==5 and r.cold.first.stage==4 and r.cold.second.stage==6,(k,rc,r.stage,r.cold.first.stage,r.cold.second.stage,hex(r.cold.second.helper),m.events[-10:])
  assert [m.read(w+HO+o) for o in (0xe8,0xec,0xf0,0xf4,0xf8,0xfc,0x100)]==[0,13,1,1,0,0,0]
  assert m.read(w+RO+0x1b0)==1848 and not m.fallback
  assert m.events[:3]==[('R',0xf7010014,0),('W',0xfd586300,0),('W',0xfd587240,0)]
  assert not any(e[0]=='W' and 0xfd8d8110<=e[1]<=0xfd8d8184 for e in m.events)
  assert not any(e[0]=='W' and (0xfd586300<=e[1]<=0xfd58631c or 0xfd587240<=e[1]<=0xfd58725c) for e in m.events[3:])
  total+=len(m.events)
 print('PASS 16 narrow LPDDR4X 528->1848 prefix cases;',total,'synthetic events; original H fields; no CED0 or final map')
 rc,r,m,w=run(0,warm=True);assert rc==-3 and r.stage==1 and m.events==[('R',0xf7010014,1)]
 rc,r,m,w=run(0,fault=8);assert rc<0 and r.stage==3 and r.cold.second.stage==0
 rc,r,m,w=run(0,dual=True);assert rc==-5 and r.stage==3 and r.cold.second.stage==0
 print('PASS warm-state, MR8 timeout, dual-rank rejection; no second pass on failure')

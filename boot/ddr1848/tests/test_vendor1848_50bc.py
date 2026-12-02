#!/usr/bin/env python3
"""Original 50BC outer instructions vs checked native composition; subhelpers hooked.
Usage: python test_vendor1848_50bc.py /path/to/extracted/rk3588-ddr-recovery-v36
No physical MMIO. Also run the real native helpers with synthetic status replies.
"""
import ctypes as C, pathlib, random, re, subprocess, sys, tempfile, struct, os
TESTS=pathlib.Path(__file__).resolve().parent
D=TESTS.parent/'vendor'
V=pathlib.Path(sys.argv[1]).resolve()
sys.path.insert(0,str(V))
from test_post import CPU, code, ARGS, seed, M, H, B, P, T, S, IO, Q, U
from test_vendor1848_tempmap import original as pack_oracle
from test_prepare import HP
# Disassemble the exact original byte fixture rather than hand-transcribing mnemonics.
raw=bytes.fromhex((TESTS/'fixtures'/'oracle_50bc.hex').read_text())
assert len(raw)==0x53e4-0x50bc
with tempfile.TemporaryDirectory() as td:
 p=pathlib.Path(td);(p/'slice.S').write_text('.text\n.org 0x50bc\n'+''.join(f'.inst 0x{w[0]:08x}\n' for w in struct.iter_unpack('<I',raw)))
 subprocess.check_call([os.environ.get('CLANG','clang'),'-target','aarch64-none-elf','-c',str(p/'slice.S'),'-o',str(p/'slice.o')])
 listing=subprocess.check_output([os.environ.get('LLVM_OBJDUMP','llvm-objdump'),'-d','--start-address=0x50bc','--stop-address=0x53e4',str(p/'slice.o')],text=True)
for line in listing.splitlines():
 m=re.match(r'\s*([0-9a-f]+):\s+[0-9a-f]{8}\s+(\S+)\s*(.*)',line)
 if m:code[int(m[1],16)]=(m[2],m[3].split('//')[0].split(' <')[0].strip())
ARGS.update({0x1174:5,0xdec:3,0x2dd8:3,0xc6ec:3,0x2748:5,0xcb78:3})
DELAY=C.CFUNCTYPE(None,C.c_void_p,U)
class Native(C.Structure):_fields_=[('base',C.POINTER(IO)),('delay',DELAY),('header',Q),('ref_hz',U),('polls',U),('last_failed',U)]
class Result(C.Structure):_fields_=[('stage',U),('ch',U),('helper',U),('type_rank',U),('mr8',U),('error',C.c_int)]
class Board(M):
 def __init__(self,mem):super().__init__(mem);self.fail_at=None;self.calls=0
 def helper(self,fn,args):
  a=args[:ARGS[fn]]
  if fn==0x1174:
   g=[self.read(a[0]+4*i) for i in range(27)];c=[self.read(a[1]+4*i) for i in range(3)]
   pair,_=pack_oracle(g,c,a[4],[self.read(a[2]),self.read(a[3])]);self.write(a[2],pair[0]);self.write(a[3],pair[1]);return 0,0
  if fn==0xdec:return 0,0 if a[1] else 0x40000000
  self.events.append(('H',fn,*a));self.calls+=1
  if self.fail_at==self.calls:return -7,0
  if fn==0x2dd8:return 0,self.read(a[0]+0x10094)&255
  return 0,0
class NativeBoard(M):
 def read(self,a,n=4):
  if n==4:
   for ch in range(4):
    ctl=0xf7000000+ch*0x1000000
    if a in (ctl+0x10080,ctl+0x10090,ctl+0x10c84):
     v={ctl+0x10080:0,ctl+0x10090:0x10000,ctl+0x10c84:1}[a];self.events.append(('R',a,v));return v
  return super().read(a,n)
def fixture(k):
 rng=random.Random(50+k);m=seed(k,rng,8,0,0)
 for o,v in [(0x80,0xfd58a000),(0xc0,0xfd588000)]:m.write(H+o,v,8)
 m.write(H+0x100,0);m.write(H+0xf0,k&1);m.write(H+0xe8,k//2&1);m.write(H+0xec,k//4&1)
 m.write(B+0x1b0,1848);m.write(B+0x1b8,4);m.write(B+0x230,T,8);m.write(T,1848);m.write(P+0x2c,1848)
 for ch in range(4):
  ctl=0xf7000000+ch*0x1000000;m.write(H+0xd8+4*ch,ch);m.write(H+32*ch+24,0xfe000000+ch*0x2000,8)
  for j,v in enumerate([1,10,3,1,1,0,16,0,0,0]+[0]*17):m.write(B+108*ch+4*j,v)
  m.write(ctl+0x10094,rng.randrange(256));m.write(ctl+0x10100,rng.getrandbits(32));m.write(ctl+0x10000,0x00080000)
 m.events.clear();return m
# Test-only stubs: the original CPU uses identical helper return values.
STUB='''#include "vendor1848_50bc.h"
#include "vendor1848_cb78.h"
int dfs_native_call(dfs_native*s,uint32_t f,const uint64_t a[6],uint64_t*v){return s->base->helper(s->base->ctx,f,a,v);}
int vendor1848_cb78(const dfs_prepare_io*i,uint64_t h,unsigned c,uint64_t r){uint64_t a[6]={h,c,r},v;return i->helper(i->ctx,0xcb78,a,&v);}
'''
def load(path):
 lib=C.CDLL(str(path));fn=lib.vendor1848_50bc;fn.argtypes=[C.POINTER(Native),Q,Q,C.POINTER(Result)];fn.restype=C.c_int;return fn

def run(fn,m):
 io=m.io();delay=DELAY(lambda _,us:None);s=Native(C.pointer(io),delay,0x115d0,24000000,8,0);o=Result();rc=fn(C.byref(s),H,B,C.byref(o));return rc,o

def filtered(events):
 # Four extra preflight bank reads are a deliberate checked divergence.
 assert [a for _,a,_ in events[:4]]==[0xf7010008+ch*0x1000000 for ch in range(4)]
 return events[4:]

if __name__=='__main__':
 with tempfile.TemporaryDirectory() as td:
  tmp=pathlib.Path(td);stub=tmp/'stub.c';stub.write_text(STUB);src=V/'unified/src'
  cc=['cc','-std=c11','-O2','-Wall','-Wextra','-Werror','-shared','-fPIC','-I'+str(D),'-I'+str(src)]
  parts=[str(D/'vendor1848_50bc.c'),str(D/'vendor1848_tempmap.c')]
  subprocess.check_call(cc+parts+[str(stub),str(src/'map.c'),'-o',str(tmp/'stub.so')]);fn=load(tmp/'stub.so')
  cov=set();n=0
  for k in range(128):
   base=fixture(k);a=Board(base.mem);b=Board(base.mem);cpu=CPU(a,{'x0':H,'x1':B,'sp':S,'x30':0});cpu.run(0x50bc,{0});rc,o=run(fn,b)
   assert rc==0 and o.stage==7,(rc,o.stage,o.helper)
   # The mock MR8 helper reads one synthetic register on both paths.
   assert a.events==filtered(b.events),(k,a.events,filtered(b.events))
   cov|=cpu.seen;n+=len(a.events)
  print(f'PASS 128 outer instruction-differential cases; {n} ordered MMIO/helper events; {len(cov)} original instruction addresses (narrow path)')
  for fail in range(1,17):
   b=Board(fixture(0).mem);b.fail_at=fail;rc,o=run(fn,b);assert rc==-7 and b.calls==fail and b.events[-1][0]=='H'
  for field,value in [(B+0x1b0,528),(B,2),(H+0x100,1),(H+0x80,0),(H+0xd8,1),(0xf7010008,1)]:
   b=Board(fixture(0).mem);b.write(field,value);b.events.clear();rc,o=run(fn,b);assert rc==-1 and not o.stage and not any(e[0] in ('W','H') for e in b.events)
  print('PASS 16 injected helper failures and 6 preflight rejections')
  subprocess.check_call(cc+parts+[str(D/'vendor1848_cb78.c')]+[str(p) for p in src.glob('*.c')]+['-o',str(tmp/'native.so')]);fn=load(tmp/'native.so');n=0
  for k in range(16):
   m=NativeBoard(fixture(k).mem);rc,o=run(fn,m);assert rc==0 and o.stage==7,(k,rc,o.stage,o.helper)
   assert m.read(0xfd588088)==0x4000f000
   for ch in range(4):assert m.read(0xfe00000c+ch*0x2000)==0x40
   n+=len(m.events)
  print(f'PASS 16 real native-helper compositions; {n} synthetic MMIO events including readback checks')

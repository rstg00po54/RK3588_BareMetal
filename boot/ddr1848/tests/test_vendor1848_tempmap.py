import ctypes as C, pathlib, re, subprocess, tempfile, random
TESTS=pathlib.Path(__file__).resolve().parent
P=TESTS.parent/'vendor'
code={}
for line in (TESTS/'fixtures'/'oracle1174.asm').read_text().splitlines():
 m=re.match(r'\s*([0-9a-f]+):\s+[0-9a-f]{8}\s+(\S+)\s*(.*)',line)
 if m:code[int(m[1],16)]=(m[2],m[3].split('//')[0].split(' <')[0].strip())
U=C.c_uint32; MASK=0xffffffff

def original(g,c,ch,pair):
 reg={'x0':0x1000,'x1':0x2000,'x2':0x3000,'x3':0x3004,'x4':ch,'x30':0};mem={0x1000+i*4:v for i,v in enumerate(g)};mem.update({0x2000+i*4:v for i,v in enumerate(c)});mem.update({0x3000:pair[0],0x3004:pair[1]});pc=0x1174;seen=set();eq=ls=False
 def val(x):return int(x[1:],0) if x.startswith('#') else reg.get('x'+x[1:] if x[0]=='w' else x,0)&(MASK if x[0]=='w' else (1<<64)-1)
 def put(x,v):reg['x'+x[1:] if x[0]=='w' else x]=v&(MASK if x[0]=='w' else (1<<64)-1)
 def cond(x):return {'eq':eq,'ne':not eq,'ls':ls}[x]
 def arg(a):return val(a[0])<<(val(a[1].split()[1]) if len(a)>1 else 0)
 for _ in range(300):
  seen.add(pc);op,src=code[pc];a=re.split(r',\s*(?![^\[]*\])',src) if src else [];nxt=pc+4
  if op=='ret':return [mem[0x3000],mem[0x3004]],seen
  if op=='b':nxt=int(a[0],0)
  elif op.startswith('b.'):nxt=int(a[0],0) if cond(op[2:]) else nxt
  elif op in ('cbz','cbnz'):nxt=int(a[1],0) if (val(a[0])==0)==(op=='cbz') else nxt
  elif op=='cmp':x,y=val(a[0]),val(a[1]);eq=x==y;ls=x<=y
  elif op=='csel':put(a[0],val(a[1] if cond(a[3]) else a[2]))
  elif op=='cset':put(a[0],int(cond(a[1])))
  elif op=='mov':put(a[0],val(a[1]))
  elif op=='ubfiz':put(a[0],(val(a[1])&((1<<val(a[3]))-1))<<val(a[2]))
  elif op=='ubfx':put(a[0],(val(a[1])>>val(a[2]))&((1<<val(a[3]))-1))
  elif op in ('add','sub','orr','and','bic','lsl','lsr','asr'):
   x,y=val(a[1]),arg(a[2:]);put(a[0],{'add':lambda:x+y,'sub':lambda:x-y,'orr':lambda:x|y,'and':lambda:x&y,'bic':lambda:x&~y,'lsl':lambda:x<<(y&31),'lsr':lambda:x>>(y&31),'asr':lambda:C.c_int32(x).value>>(y&31)}[op]())
  elif op in ('ldr','str'):
   b=a[1].strip('[]').split(', ');ad=val(b[0])+(val(b[1]) if len(b)>1 else 0)
   if op=='ldr':put(a[0],mem[ad])
   else:mem[ad]=val(a[0])
  else:raise ValueError((hex(pc),op,src))
  pc=nxt
 raise RuntimeError('instruction limit')
class Plan(C.Structure):_fields_=[('type_rank',U),('mr8',U),('words',(U*2)*4),('sched',U*4),('size',U*4)]
if __name__=='__main__':
 with tempfile.TemporaryDirectory() as tmp:
  so=tmp+'/map.so';subprocess.check_call(['cc','-std=c11','-O2','-Wall','-Wextra','-Werror','-shared','-fPIC',str(P/'vendor1848_tempmap.c'),'-o',so]);lib=C.CDLL(so);lib.vendor1848_pack1174.argtypes=[C.POINTER(U),C.POINTER(U),U,C.POINTER(U)];lib.vendor1848_tempmap_plan.argtypes=[C.POINTER(U*27),C.POINTER(U),C.POINTER(U),C.POINTER(Plan)]
  rng=random.Random(3588);cov=set()
  for i in range(4096):
   g=[0]*27;g[:10]=[rng.choice([1,2,4]),rng.randrange(9,13),rng.randrange(2,4),rng.randrange(3),rng.randrange(3),rng.randrange(2),rng.randrange(13,19),rng.choice([0,*range(13,19)]),rng.randrange(13,19),rng.randrange(13,19)];c=[1848,rng.randrange(32),rng.randrange(1,5)];ch=i%4;seed=[rng.getrandbits(32),rng.getrandbits(32)];expected,seen=original(g,c,ch,seed);out=(U*2)(*seed);assert lib.vendor1848_pack1174((U*27)(*g),(U*3)(*c),ch,out)==0;assert expected==list(out),(i,g,c,ch,seed,expected,list(out));cov.update(seen)
  print(f'PASS 1174: 4096 instruction-differential cases, {len(cov)}/{len(code)} decoded instructions')
  g=((U*27)*4)();c=(U*3)(1848,8,4);mr=(U*4)(0x18,0x19,0x1a,0x1b)
  for i in range(4):g[i][:10]=[1,10,3,1,1,0,16,0,0,0];g[i][14]=i
  o=Plan();assert lib.vendor1848_tempmap_plan(g,c,mr,C.byref(o))==0;assert o.type_rank==0x4000f000 and o.mr8==0x1b1a1918 and list(o.size)==[0x40]*4 and list(o.sched)==[0,1,2,3]
  for k in range(2):
   pair=[0,0]
   for ch in range(2*k,2*k+2):
    pair,_=original(list(g[ch]),list(c),ch,pair)
    assert list(o.words[ch])==pair
  print('PASS 50BC narrow plan:',hex(o.type_rank),hex(o.mr8),[[hex(v) for v in p[:2]] for p in o.words],list(o.size))
  for i in range(4):
   for j in range(10):
    old=g[i][j];g[i][j]=old+1;assert lib.vendor1848_tempmap_plan(g,c,mr,C.byref(o))==-1;assert bytes(o)==bytes(Plan());g[i][j]=old
  for i in range(4):
   old=mr[i];mr[i]=256;assert lib.vendor1848_tempmap_plan(g,c,mr,C.byref(o))==-1;mr[i]=old
  print('PASS 44 rejection cases; no MMIO backend')

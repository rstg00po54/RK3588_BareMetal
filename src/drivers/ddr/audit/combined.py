import sys, pathlib, os
sys.path.insert(0,sys.argv[1]);from test_prepare import *
exec((ROOT/'test_handoff_chain.py').read_text().split('\nwith tempfile.TemporaryDirectory() as tmp:')[0])
class Board(PlatformBoard):
 def __init__(self,mem,k):super().__init__(mem,8,k,False);self.entry=True
 def read(self,a,n=4):
  if self.entry and a==0xf7010014 and n==4:
   self.entry=False;self.events.append(('R',a,0));return 0
  if n==4:
   for ch in range(4):
    c=0xf7010000+ch*0x1000000;p=0xfe0c0000+ch*0x10000
    if a==c+0x94 and self.raw(c+0x84)>>8==8:v=0x12
    elif a==p+0x684:v=self.raw(a)|1
    elif a in (p+0x69c,p+0x6a0):v=0x00140014
    elif a in (p+0x68c,p+0x690):v=0
    elif a==c+0x14:v=1
    elif a==c+0xc84:v=1
    else:continue
    self.events.append(('R',a,v));return v
  return super().read(a,n)
lib=C.CDLL(sys.argv[2]);AP=C.CFUNCTYPE(C.c_int,V,Q,Q,V);lib.vendor1848_main.argtypes=[C.POINTER(Native),Q,U,C.POINTER(IO),AP,V,V];lib.main_final_registers.argtypes=[C.POINTER(Native),Q];lib.report_size.restype=U;lib.report_fields.argtypes=[V,C.POINTER(U)]
for k in range(6):
 seed,*_=fixture4(k,False);m=Board({a:v for a,v in seed.mem.items() if a>=0xf0000000},k);s,io,d=mk(m);io.helper=HP();w=0x800000+k*0x10000;ram={};access=[]
 def dr(_,a):access.append(('R',a));return ram.get(a,0) ^ (1 if k==5 and a==0x20000000c else 0)
 def dw(_,a,v):access.append(('W',a));ram[a]=v
 dio=IO(None,RD(dr),WR(dw),R64(),HP());approve=AP(lambda _,h,r,o:-77 if k==4 else 0);out=C.create_string_buffer(lib.report_size());report=(U*25)();rc=lib.vendor1848_main(C.byref(s),w,0x3c00,C.byref(dio),approve,None,out);lib.report_fields(out,report);print('case',k,'rc',rc,'report',list(report),'DRAM events',len(access),'MMIO',len(m.events),'last',m.events[-8:],flush=True)
 if k==4:
  assert rc==-77 and report[0]==5 and not access and not report[3];continue
 if k==5:
  assert rc==-2 and report[0]==6 and len(access)==256 and not report[3];continue
 assert rc==0 and list(report[:9])==[9,0,4,4,5,7,0,2,3] and list(report[9:13])==[7]*4
 assert not m.fallback and len(access)==256;before=len(m.events);assert lib.main_final_registers(C.byref(s),w+0x3440)==0;assert len(m.events)-before==22;print('final regs events',len(m.events)-before)
 if os.environ.get('DDR1848_TRACE_DIR'):
  trace=pathlib.Path(os.environ['DDR1848_TRACE_DIR']);trace.mkdir(parents=True,exist_ok=True)
  (trace/f'ddr1848-addr-{k}.txt').write_text(''.join(f'{e[0]} {hex(e[1])}\n' for e in m.events if e[0] in ('R','W') and e[1]>=0xf0000000))
print('PASS 4 full native model cases; 2 fail-closed cases; no physical access')

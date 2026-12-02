#!/usr/bin/env python3
"""Compare CB78 ordered MMIO and resulting register state to original instructions.
Usage: python test_vendor1848_cb78.py /path/to/extracted/rk3588-ddr-recovery-v36
Uses the V36 B98C interpreter and native timing implementation, no physical MMIO.
"""
import ctypes as C
import pathlib, random, re, subprocess, sys, tempfile
TESTS=pathlib.Path(__file__).resolve().parent
P=TESTS.parent/'vendor'
V=pathlib.Path(sys.argv[1]).resolve()
sys.path.insert(0,str(V))
from test_post import CPU, M, seed, code, H, B, S, IO, Q, U
for line in (TESTS/'fixtures'/'oracle_cb78.asm').read_text().splitlines():
    m=re.match(r'\s*([0-9a-f]+):\s+[0-9a-f]{8}\s+(\S+)\s*(.*)',line)
    if m: code[int(m[1],16)]=(m[2],m[3].split('//')[0].split(' <')[0].strip())
assert code[0xcc44]==('csinc','w3, w1, wzr, eq')

def original(m,ch):
    cpu=CPU(m,{'x0':H,'x1':ch,'x2':B,'sp':S,'x30':0})
    cpu.run(0xcb78,{0xcc44})
    # The V36 interpreter lacks CSINC. Execute this one instruction exactly:
    # Rd = Rn if condition holds; otherwise Rm+1.
    cpu.put('w3',cpu.val('w1') if cpu.cond('eq') else 1)
    cpu.seen.add(0xcc44)
    cpu.run(0xcc48,{0})
    return cpu.seen

with tempfile.TemporaryDirectory() as d:
    src=V/'unified/src'; so=d+'/cb78.so'
    subprocess.check_call(['cc','-std=c11','-O2','-Wall','-Wextra','-Werror','-shared','-fPIC','-I'+str(src),str(P/'vendor1848_cb78.c'),*(str(src/f) for f in ('dfs_post.c','dfs_prepare.c','dfs_transition.c')),'-o',so])
    lib=C.CDLL(so);fn=lib.vendor1848_cb78;fn.argtypes=[C.POINTER(IO),Q,U,Q];fn.restype=C.c_int
    rng=random.Random(3588);cov=set();events=0
    for k in range(1024):
        ch=k%4;bank=k//4%4;typ=7+k//16%2;rank=1+k//32%2
        e8=k//64%2;ec=k//128%2;ctl=0xf7000000+ch*0x1000000;phy=0xfe0c0000+ch*0x10000
        base=seed(k,rng,typ,bank,0)
        base.write(H+0xe8,e8);base.write(H+0xec,ec);base.write(B+108*ch,rank)
        base.write(ctl+0x10100,(rng.getrandbits(32)&~1)|(k//256%2))
        base.write(phy+0xe04,rng.getrandbits(32));base.events.clear()
        a=M(base.mem);b=M(base.mem);io=b.io();cov|=original(a,ch)
        assert fn(C.byref(io),H,ch,B)==0
        assert a.events==b.events,(k,a.events,b.events)
        assert {x:y for x,y in a.mem.items() if x>=0xf0000000}=={x:y for x,y in b.mem.items() if x>=0xf0000000}
        events+=len(a.events)
    n=sum(0xcb78<=i<0xccb4 for i in cov);assert n==79,n
    for field,value in [(B+0x1b4,9),(B,0),(H,0),(H+8,0),(H+0xc8,0)]:
        m=seed(0,rng,8,0,0);m.write(field,value);m.events.clear();io=m.io()
        assert fn(C.byref(io),H,0,B)==-1 and not any(e[0]=='W' for e in m.events)
    print(f'PASS 1024 CB78 cases; {events} ordered MMIO events; {n}/79 instructions; 5 rejection cases')

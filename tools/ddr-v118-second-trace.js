// Offline exact-v1.18 instruction subset, no physical IO.
function analyze(blob,options={}){
const B=0xff001000,P=0xff081000,T=0xff082000,R=0xff080000,H=0xff083000,STOP=0xff090000,CTL=0xf7000000,PHY=0xfe0c0000;
// Extra space models the original log buffer at ff100000, not DDR.
const buf=new Uint8Array(options.mainRun?0x200000:0x100000);buf.set(blob,B-0xff000000);const dv=new DataView(buf.buffer);
if(options.main528){
 if(!options.mainRun||!options.post50bc)throw Error("main528 requires mainRun");
 // Exact v1.18 parameter table: same three data fields as pack-ddr528-reference.sh.
 // Change the interpreter's private memory only; no instruction patch or image output.
 const base=B-0xff000000,tag=base+0x115d0;
 if(dv.getUint32(tag,true)!==0x12345678||dv.getUint32(tag+4,true)!==5)throw Error("unexpected parameter table");
 const g=tag+4+(buf[tag+4+4+2]-1)*4,lp=tag+4+(buf[tag+4+4+24]-1)*4;
 if(g+20!==base+0x11618||lp!==base+0x11658||dv.getUint32(g+20,true)!==0x5100||dv.getUint32(lp,true)!==0x210738)throw Error("unexpected original parameter values");
 dv.setUint32(lp,0x210210,true);dv.setUint32(g+20,0x5110,true);
}
const regs=Array(32).fill(0n), mmio=new Map(), trace=[];let calls=[],pc=0,steps=0,curpc=0,checkpoints=[],dram=new Map(),dramReads=0,dramWrites=0,dramBases=new Set(),N=0,Z=0,C=0,V=0,phase="";
const mask=n=>(1n<<BigInt(n))-1n;
const trunc=(v,n)=>v&mask(n),sign=(v,n)=>BigInt.asIntN(n,BigInt(v));
const sx=(x,n)=>Number(sign(BigInt(x),n));
const get=(r,n=64,sp=false)=>r===31&&!sp?0n:trunc(regs[r],n);
const put=(r,v,n=64,sp=false)=>{if(r!==31||sp)regs[r]=trunc(BigInt(v),n)};
const rot=(x,r,n)=>{r%=n;return trunc((x>>BigInt(r))|(x<<BigInt(n-r)),n)};
const shift=(x,t,k,n)=> t===0?trunc(x<<BigInt(k),n):t===1?x>>BigInt(k):t===2?trunc(sign(x,n)>>BigInt(k),n):rot(x,k,n);
function flags(a,b,n,sub){a=trunc(a,n);b=trunc(b,n);let r=trunc(sub?a-b:a+b,n),s=1n<<BigInt(n-1);N=Number(!!(r&s));Z=Number(!r);C=Number(sub?a>=b:a+b>mask(n));V=Number(!!(((sub?(a^b):~(a^b))&(a^r))&s));}
function cond(c){return [Z,!Z,C,!C,N,!N,V,!V,C&&!Z,!C||Z,N===V,N!==V,!Z&&N===V,Z||N!==V,true,true][c]}
function logicflags(v,n){N=Number(!!(v&(1n<<BigInt(n-1))));Z=Number(!v);C=V=0}
function ext(x,o){const n=[8,16,32,64,8,16,32,64][o];return o>=4?sign(x,n):trunc(x,n)}
function logical(N,imms,immr,n){const len=31-Math.clz32((N<<6)|((~imms)&63));if(len<1)throw Error("logical immediate");const e=1<<len,s=imms&(e-1),r=immr&(e-1);let v=rot(mask(s+1),r,e),out=0n;for(let j=0;j<n;j+=e)out|=v<<BigInt(j);return out;}
function ismm(a){return (a>=CTL&&a<CTL+0x400000&& !options.post50bc)||(a>=PHY&&a<PHY+0x1000)|| (options.post50bc&&((a>=CTL&&a<CTL+0x4000000&&((a-CTL)%0x1000000)<0x400000)||(a>=PHY&&a<PHY+0x40000)||(a>=0xfe000000&&a<0xfe008000)||(a>=0xfd580000&&a<0xfd5a0000)||(a>=0xfd7c0000&&a<0xfd8e0000)))}
// Ideal sparse byte memory for four temporary test windows, strictly offline.
const isdram=(a,n)=>options.mainComplete&&phase==="main"&&[0,0x200000000,0x400000000,0x600000000].some(base=>a>=base&&a+n<=base+0x10000000);
function read(a,n){a=Number(a);if(isdram(a,n)){dramReads++;let v=0n;for(let j=0;j<n;j++)v|=BigInt(dram.get(a+j)||0)<<BigInt(j*8);return v;}if(ismm(a)){if(n!==4||a%4)throw Error("MMIO width");let v=mmio.get(a)||0;if(a===CTL+0x10c84&&phase==="electrical"){if(mmio.get(CTL+0x10c80)!==1)throw Error("commit");v=1;}// Scripted acknowledgements for the same native-test seed. The PC
// discriminates the initial DFI start and later switch wait; not a PHY model.
// Main-run synthetic replies. Model the measured single rank per channel.
// CA windows and mode8 data are scripted; not a physical DDR simulation.
if(phase==="main"&&a>=CTL&&a<CTL+0x4000000){
let off=(a-CTL)%0x1000000,base=a-off,ch=(base-CTL)/0x1000000,p=PHY+ch*0x10000;
if(off===0x10c84)v=1;
if(off===0x10080)v&=0x7fffffff;
if(off===0x10090)v=0x10000;
if(off===0x10514)v=(curpc-B===0x29c0)?0:1;
if(off===0x10014)v=curpc-B===0x9a34?0:1;
if(off===0x10094){let mr=(mmio.get(base+0x10084)>>>8)&255,rank=(mmio.get(base+0x10080)>>>4)&3,d=((mmio.get(p+0xa2c)||0)>>>6)&31;
if(mr===12)v=rank===2?0:(d>=8&&d<=18&&!(d&1)?0x5c:0);
else if(mr===14)v=0x5d;else if(mr===8)v=0x12;else if(mr===5)v=1;else v=0;
}
}
if(phase==="main"&&a>=PHY&&a<PHY+0x40000){let off=(a-PHY)%0x10000;if(off===0xb4)v=0x5dfc01ff;if(off===0x3cc)v=1;if(off===0xa24&&(v&1))v|=2;if(off>=0x1f0&&off<=0x254)v=off===0x254?0:0x00e000d8;}
if(phase==="main"&&a>=0xfd800000&&a<0xfd810000&&(a-0xfd800000)%0x4000===0x18)v=0x8000;
if(phase==="full89dc"&&a>=CTL&&a<CTL+0x4000000){
let off=(a-CTL)%0x1000000;
if(off===0x10c84)v=1;
if(off===0x10080)v&=0x7fffffff;
if(off===0x10090)v=0;
if(off===0x10514)v=(curpc-B===0x29c0)?0:1;
if(off===0x10014)v=1;
}
if(phase==="full89dc"&&a>=PHY&&a<PHY+0x40000){let off=(a-PHY)%0x10000;if(off===0xb4)v=0x40000;if(off===0x3cc)v=1;}
if(phase==="full89dc"&&a>=0xfd800000&&a<0xfd810000&&(a-0xfd800000)%0x4000===0x18)v=0x8000;
if(phase==="post50bc"&&a>=CTL&&a<CTL+0x4000000){
let off=(a-CTL)%0x1000000,base=a-off;
if(off===0x10c84)v=1;
if(off===0x10080)v&=0x7fffffff;
if(off===0x10090)v=0x10000;
if(off===0x10094){const mr=(mmio.get(base+0x10084)>>>8)&255;v=mr===8?0x12:mr===5?1:0x5c;}
}
// Candidate-dependent ideal sample vector, only at actual late scoring reads.
if(options.scanSamples&&phase==="main"&&[0xa3e4,0xa3e8,0xb664,0xb668].includes(curpc-B)){
 const first=curpc-B<0xb000,off=a&65535,base=a-off,k=first?((mmio.get(base+0xb48)||0)>>>15)&7:((mmio.get(base+0xb00)||0)>>>15)&7,f=first?((mmio.get(base+0xb48)||0)>>>11)&7:((mmio.get(base+0xb00)||0)>>>11)&7;
 const isA=off<0x614,j=(off-(isA?0x190:0x614))/12;
 const low=100+(isA?40-Math.abs(k-((j+2)%8))*3-Math.abs(f-((j+3)%8))*2:0);
 const high=120+(isA?40-Math.abs(k-((j+5)%8))*3-Math.abs(f-((j+1)%8))*2:0);
 v=low|(high<<16);
}
trace.push(["R",a,v]);return BigInt(v)}
let k=a-0xff000000;if(k<0||k+n>buf.length)throw Error("read "+a.toString(16));return n===8?dv.getBigUint64(k,true):BigInt(n===4?dv.getUint32(k,true):n===2?dv.getUint16(k,true):dv.getUint8(k));}
function write(a,v,n){a=Number(a);v=trunc(BigInt(v),8*n);if(isdram(a,n)){dramWrites++;dramBases.add(Math.floor(a/0x200000000)*0x200000000);if(dram.size>65536)throw Error("DDR model limit");for(let j=0;j<n;j++)dram.set(a+j,Number(v>>BigInt(j*8)&255n));return;}if(ismm(a)){if(n!==4||a%4)throw Error("MMIO width");mmio.set(a,Number(v));trace.push(options.audit?["W",a,Number(v),curpc-B]:["W",a,Number(v)]);return}let k=a-0xff000000;if(k<0||k+n>buf.length)throw Error("write "+a.toString(16));if(n===8)dv.setBigUint64(k,v,true);else if(n===4)dv.setUint32(k,Number(v),true);else if(n===2)dv.setUint16(k,Number(v),true);else dv.setUint8(k,Number(v));}
function call(off,args,label){
phase=label;trace.length=0;regs.fill(0n);args.forEach((v,j)=>put(j,BigInt(v)));regs[31]=0xff0f0000n;regs[30]=BigInt(STOP);pc=B+off;steps=0;if(label==="scoreFirst"){put(26,BigInt(PHY));put(29,0xff080800n);put(10,BigInt(options.scoreFirst.coarse));put(8,BigInt(options.scoreFirst.fine));put(1,0n);put(4,0n);put(5,12n);put(6,0n);write(0xff0808d8,0xff080000n-0x8c8n,8);}if(label==="score"){put(21,BigInt(PHY));put(26,BigInt(options.score.coarse));put(8,BigInt(options.score.fine));put(2,0xff080000n);put(3,0n);put(4,12n);}
while(pc!==STOP){if(label==="scoreFirst"&&pc===B+0xa460)break;if(label==="score"&&pc===B+0xb6ac)break;
if(++steps>(options.post50bc?200000:10000))throw Error("limit "+label+" "+(pc-B).toString(16));
if(options.mainRun&&phase==="main"&&[0x9e24,0xa8b8,0xaa04,0xaa68,0xab40,0xab44,0xb92c,0xb930,0xb96c].concat(options.mainComplete?[]:[0xac20]).includes(pc-B)){
 const args=regs.slice(0,8).map(x=>x.toString(16));
 const H0=Number(read(B+0x12610,8)),R0=Number(read(B+0x12618,8));
 const flags=Array.from({length:7},(_,j)=>Number(read(H0+0xe8+4*j,4)));
 const geo=Array.from({length:4},(_,ch)=>Array.from({length:12},(_,j)=>Number(read(R0+ch*0x6c+j*4,4))));
 const t=Number(read(R0+0x230,8)),p=Number(read(R0+0x228,8));checkpoints.push({timing0:Number(read(t,4)),paramFreq:Number(read(p+0x2c,4)),pc:(pc-B).toString(16),steps,args,flags,geo,writes:trace.filter(x=>x[0]==="W").length});
 if(!options.mainComplete&&pc===B+(options.stopAt||(options.main528?0xac20:0xaa68)))break;
}
if((options.full89dc||options.mainRun)&&[B+0x105fc,B+0x100f4,B+0x10070].includes(pc)){pc=Number(regs[30]);continue}
if(pc===B+0xa0c){for(let j=0n;j<regs[2];j++)write(regs[0]+j,regs[1],1);pc=Number(regs[30]);continue}
curpc=pc;const cur=pc,w=dv.getUint32(pc-0xff000000,true);pc+=4;
const match=(m,v)=>((w&m)>>>0)===v;
const sf=w>>>31,n=sf?64:32,rd=w&31,rn=(w>>>5)&31,rm=(w>>>16)&31,ra=(w>>>10)&31,imm12=(w>>>10)&4095;
const a=get(rn,n),b=get(rm,n);
try{
if(w===0xd503201f)continue;
if(match(0x9f000000,0x90000000)||match(0x9f000000,0x10000000)){let d=sx(((w>>>5)&0x7ffff)*4+((w>>>29)&3),21);put(rd,BigInt((sf?(cur&~4095)>>>0:cur)+(sf?d*4096:d)));continue}
if(match(0x7c000000,0x14000000)){if(sf){put(30,BigInt(pc));if(options.audit&&phase==="main"&&((cur-B>=0xab44&&cur-B<0xb978)||(cur-B>=0xa2c0&&cur-B<0xa500&&checkpoints.some(x=>x.pc==="ab44")))){const to=cur-B+4*sx(w&0x3ffffff,26);if(to!==0x100f4)calls.push({pc:cur-B,to,steps,writes:trace.filter(x=>x[0]==="W").length,args:regs.slice(0,8).map(x=>x.toString(16))});}}pc=cur+4*sx(w&0x3ffffff,26);continue}
if(match(0xff000010,0x54000000)){if(cond(w&15))pc=cur+4*sx((w>>>5)&0x7ffff,19);continue}
if(match(0x7e000000,0x34000000)){if((get(rd,n)===0n)!==Boolean((w>>>24)&1))pc=cur+4*sx((w>>>5)&0x7ffff,19);continue}
if(match(0x7e000000,0x36000000)){let bit=(w>>>31)*32+((w>>>19)&31);if((!(get(rd)&(1n<<BigInt(bit))))!==Boolean((w>>>24)&1))pc=cur+4*sx((w>>>5)&0x3fff,14);continue}
if(match(0xfffffc1f,0xd65f0000)||match(0xfffffc1f,0xd61f0000)||match(0xfffffc1f,0xd63f0000)){if(match(0xfffffc1f,0xd63f0000))put(30,BigInt(pc));pc=Number(get(rn));continue}
if(match(0x1f000000,0x11000000)||match(0x1f200000,0x0b000000)||match(0x1f200000,0x0b200000)){
const sub=!!(w&0x40000000),S=!!(w&0x20000000),im=match(0x1f000000,0x11000000),ex=match(0x1f200000,0x0b200000);
let x=get(rn,n,im||ex),y=im?BigInt(imm12)*((w&0x400000)?4096n:1n):ex?ext(get(rm), (w>>>13)&7)<<BigInt((w>>>10)&7):shift(b,(w>>>22)&3,(w>>>10)&63,n);
if(S)flags(x,y,n,sub);put(rd,sub?x-y:x+y,n,!S&&(im||ex));continue}
if(match(0x1f800000,0x12000000)||match(0x1f000000,0x0a000000)){
let op=(w>>>29)&3,y=match(0x1f800000,0x12000000)?logical((w>>>22)&1,(w>>>10)&63,(w>>>16)&63,n):shift(b,(w>>>22)&3,(w>>>10)&63,n);
if(match(0x1f000000,0x0a000000)&&(w&(1<<21)))y=trunc(~y,n);
let v=op===0||op===3?a&y:op===1?a|y:a^y;put(rd,v,n);if(op===3)logicflags(v,n);continue}
if(match(0x1f800000,0x12800000)){let op=(w>>>29)&3,k=BigInt(((w>>>21)&3)*16),v=BigInt((w>>>5)&65535)<<k;put(rd,op===0?~v:op===2?v:(get(rd,n)&~(65535n<<k))|v,n);continue}
if(match(0x1f800000,0x13000000)){let op=(w>>>29)&3,r=(w>>>16)&63,s=(w>>>10)&63,width=s>=r?s-r+1:s+1;let v=s>=r?trunc(a>>BigInt(r),width):trunc(a,width)<<BigInt(n-r);if(op===0){let top=s>=r?width:n-r+width;v=sign(v,top)}else if(op===1){let m=s>=r?mask(width):mask(width)<<BigInt(n-r);v=(get(rd,n)&~m)|v}put(rd,v,n);continue}
if(match(0x1fe00000,0x1a800000)){let x=cond((w>>>12)&15)?a:((w>>>30)&1)?((w>>>10)&1)?-b:~b:((w>>>10)&1)?b+1n:b;put(rd,x,n);continue}
if(match(0x1fe00000,0x1a400000)){if(cond((w>>>12)&15))flags(a,(w&(1<<11))?BigInt(rm):b,n,!!(w&0x40000000));else{N=(w>>>3)&1;Z=(w>>>2)&1;C=(w>>>1)&1;V=w&1}continue}
if(match(0x1fe00000,0x1ac00000)){let op=(w>>>10)&63;let x=op===2?(b?a/b:0n):op===3?(b?sign(a,n)/sign(b,n):0n):op>=8&&op<=11?shift(a,op-8,Number(b%BigInt(n)),n):null;if(x===null)throw Error("2src");put(rd,x,n);continue}
if(match(0x1f000000,0x1b000000)){let op=(w>>>21)&7;let x=op===0?a*b:op===1?sign(a,32)*sign(b,32):op===5?trunc(a,32)*trunc(b,32):null;if(x===null)throw Error("3src");put(rd,get(ra,n)+((w&(1<<15))?-x:x),n);continue}
if(match(0x3b000000,0x39000000)||match(0x3b000000,0x38000000)){
if(w&(1<<26))throw Error("vector");let size=w>>>30,bytes=1<<size,op=(w>>>22)&3,base=get(rn,64,true),adr=base,post=0n;
if(match(0x3b000000,0x39000000))adr+=BigInt(imm12*bytes);
else if(w&(1<<21)){adr+=ext(get(rm),(w>>>13)&7)<<BigInt((w&(1<<12))?size:0)}
else{let d=BigInt(sx((w>>>12)&511,9)),mode=(w>>>10)&3;if(mode===1)post=d;else{adr+=d;if(mode===3)put(rn,adr,64,true)}}
if(op===0)write(adr,get(rd),bytes);else {let v=read(adr,bytes);put(rd,op>=2?sign(v,bytes*8):v,op===2?64:op===3?32:bytes===8?64:32)}
if(post)put(rn,base+post,64,true);continue}
if(match(0x3a000000,0x28000000)){
if(w&(1<<26))throw Error("vector pair");let op=w>>>30,bytes=op===2?8:4,base=get(rn,64,true),mode=(w>>>23)&3,d=BigInt(sx((w>>>15)&127,7)*bytes),adr=mode===1?base:base+d;
if(mode===3)put(rn,adr,64,true);
if(w&(1<<22)){put(rd,read(adr,bytes),bytes*8);put(ra,read(adr+BigInt(bytes),bytes),bytes*8)}else{write(adr,get(rd),bytes);write(adr+BigInt(bytes),get(ra),bytes)}
if(mode===1)put(rn,base+d,64,true);continue}
if(match(0x3b000000,0x18000000)){let op=w>>>30,adr=cur+4*sx((w>>>5)&0x7ffff,19);put(rd,read(adr,op===1?8:4),op===0?32:64);continue}
throw Error("unsupported");
}catch(e){throw Error(label+" at "+(cur-B).toString(16)+" word "+w.toString(16)+" step "+steps+": "+e.message+" regs "+regs.slice(0,8).map(x=>x.toString(16)).join(","))}
}
return {steps,rc:Number(regs[0]),trace:trace.slice()};
}
if(options.mainRun){
 if(!options.post50bc)throw Error("mainRun requires expanded MMIO ranges");
 try{const v=call(0x992c,[],"main");return {handoff:options.handoff?[0x104000,0x1fe000,0x110000].map((address,j)=>({address,bytes:Array.from({length:[320,780,80][j]},(_,k)=>dram.get(address+k)||0)})):undefined,calls:options.audit?calls:undefined,dramReads,dramWrites,bases:[...dramBases],rc:v.rc,returned:pc===STOP,steps:v.steps,checkpoints,stoppedAt:(pc-B).toString(16),reads:v.trace.filter(x=>x[0]==="R").length,writes:v.trace.filter(x=>x[0]==="W").length,last:v.trace.slice(-12),allWrites:v.trace.filter(x=>x[0]==="W").map(x=>x.slice(1))};}
 catch(e){return {dramReads,dramWrites,bases:[...dramBases],error:String(e),checkpoints,last:trace.slice(-12),pc:(curpc-B).toString(16)};}
}
if(options.score){
// Execute the original scoring loop only. No timing or MMIO writes.
const q=options.score;
if(![q.a,q.b,q.old].every((a,j)=>Array.isArray(a)&&a.length===(j===2?16:8)&&a.every(v=>Number.isInteger(v)&&v>=0&&v<=0xffffffff))||![q.fine,q.coarse].every(v=>Number.isInteger(v)&&v>=0&&v<=255))throw Error("invalid score vector");
for(let j=0;j<8;j++){mmio.set(PHY+0x190+12*j,q.a[j]);mmio.set(PHY+0x614+12*j,q.b[j]);}
for(let j=0;j<16;j++)write(0xff080000+4*j,q.old[j],4);
const r=call(0xb64c,[],"score");return {steps:r.steps,after:Array.from({length:16},(_,j)=>Number(read(0xff080000+4*j,4)))};
}
if(options.scoreFirst){
const q=options.scoreFirst;
if(![q.a,q.b,q.old].every((a,j)=>Array.isArray(a)&&a.length===(j===2?2:8)&&a.every(v=>Number.isInteger(v)&&v>=0&&v<=0xffffffff))||![q.fine,q.coarse].every(v=>Number.isInteger(v)&&v>=0&&v<=7))throw Error("invalid first score vector");
for(let j=0;j<8;j++){mmio.set(PHY+0x190+12*j,q.a[j]);mmio.set(PHY+0x614+12*j,q.b[j]);}
for(let j=0;j<2;j++)write(0xff080000+4*j,q.old[j],4);
const r=call(0xa3c8,[],"scoreFirst");return {steps:r.steps,after:Array.from({length:2},(_,j)=>Number(read(0xff080000+4*j,4)))};
}
const hex=x=>Number(x).toString(16);
const setup=()=>{write(H,CTL,8);write(H+8,PHY,8);for(const [o,v] of [[0xe8,0],[0xec,13],[0xf0,1],[0xf4,1],[0xf8,0]])write(H+o,v,4)};
const seed=()=>{for(const [o,v] of [[0,0x44005011],[0xa1c,0x20820],[0xb0,0x2000017e],[0xb4,0x00200100],[0xb8,0x2640],[0xbf4,9]])mmio.set(PHY+o,v)};
let a=call(0x6dc4,[R,P,T,528,8,0],"generator0");let geom=Array.from({length:15},(_,j)=>Number(read(R+j*4,4)));setup();let c=call(0x5e38,[H,0,R,0],"controller0");seed();let e=call(0x32a0,[H,0,R,0,0,0],"electrical");let p=call(0x6aac,[H,0,R,0,0,0],"phy0");
const baseline={steps:[a.steps,c.steps,e.steps,p.steps],counts:[c.trace.length,e.trace.length,p.trace.length],geom,mstr:hex(mmio.get(CTL+0x10000)),phy:hex(mmio.get(PHY+0xb0))};
if(JSON.stringify(baseline.steps)!==JSON.stringify([641,497,436,313])||baseline.mstr!=="3080002"||baseline.phy!=="2002ef7f")throw Error("baseline mismatch "+JSON.stringify(baseline));
const snapshot0=new Map(mmio);
for(let ch=0;ch<4;ch++)for(let j=0;j<12;j++)write(R+ch*0x6c+j*4,[1,10,3,1,1,0,16,0,0,0,16,0][j],4);
let g=call(0x6dc4,[R,P,T,528,8,1],"generator1");mmio.clear();setup();let c1=call(0x5e38,[H,0,R,1],"controller1");seed();let e1=call(0x32a0,[H,0,R,0,0,0],"electrical");let p1=call(0x6aac,[H,0,R,0,1,0],"phy1");
if(options.post50bc){
// Isolated synthetic checkpoint, not the full original main path.
// Fill descriptor bases by executing cf38 itself. All four channels
// share the generated CH0 starting profile; MRR/commit replies scripted.
const initial=[...mmio];
for(let ch=1;ch<4;ch++)for(const [addr,value] of initial){
 if(addr>=CTL&&addr<CTL+0x400000)mmio.set(addr+ch*0x1000000,value);
 if(addr>=PHY&&addr<PHY+0x1000)mmio.set(addr+ch*0x10000,value);
}
call(0xcf38,[H],"descriptor");
for(let ch=0;ch<4;ch++){
 write(H+0xd8+4*ch,ch,4);
 if(options.trainedDfi)mmio.set(CTL+ch*0x1000000+0x580,0x07110204);
}
const input=[...mmio];
if(options.full89dc){
 mmio.clear();for(const [a,v] of [[0xfd7c0280,0x104],[0xfd7c0304,0x165],[0xfd7c0594,0x80]])mmio.set(a,v);
 for(let ch=0;ch<4;ch++)for(const [o,v] of [[0,0x44005011],[0xa1c,0x20820],[0xb0,0x2000017e],[0xb8,0x2640]])mmio.set(PHY+ch*0x10000+o,v);
 const seedRegs=[...mmio];
 if(options.first89dc)call(0x6dc4,[R,P,T,528,8,0],"generator0");
 const r=call(0x89dc,[H,R,options.first89dc?0:1],"full89dc");return {steps:r.steps,rc:r.rc,seedRegs,reads:r.trace.filter(x=>x[0]==="R").length,writes:r.trace.filter(x=>x[0]==="W").map(x=>x.slice(1))};
}

if(options.helper){
// Independent reference vectors: do not use these synthetic seeds on hardware.
const q=options.helper;
if(q.type==="refresh"){
 if(!Number.isInteger(q.row)||q.row<14||q.row>18||![528,800].includes(q.freq)||![0,1].includes(q.flag))throw Error("invalid refresh vector");
 write(R+0x18,q.row,4);
 mmio.set(CTL+0x10200,q.flag?0x136:0x36);
 mmio.set(CTL+0x604,0xa5a5f123);mmio.set(CTL+0x38,0x123456ab);mmio.set(CTL+0x608,0x5aab1234);
 const v=call(0x2748,[CTL,0,R,8,q.freq],"post50bc");
 return v.trace.filter(x=>x[0]==="W").map(x=>x.slice(1));
}
if(q.type!=="cb"||![0,1].includes(q.e8)||![0,13].includes(q.ec)||![0,1].includes(q.enabled))throw Error("invalid cb78 vector");
write(H+0xe8,q.e8,4);write(H+0xec,q.ec,4);
mmio.set(CTL+0x10100,q.enabled);mmio.set(CTL+0x10180,0xa5a500f0);mmio.set(PHY+0xe04,0x12345678);
const v=call(0xcb78,[H,0,R],"post50bc");return v.trace.filter(x=>x[0]==="W").map(x=>x.slice(1));
}
const r=call(0x50bc,[H,R],"post50bc");
// Function returns void; the x0 value at RET is not a status.
return {steps:r.steps,seedRegs:input,reads:r.trace.filter(x=>x[0]==="R").length,writes:r.trace.filter(x=>x[0]==="W").map(x=>x.slice(1))};
}
const diffs=[];for(const [addr,value] of mmio){if(snapshot0.get(addr)!==value)diffs.push([hex(addr),hex(snapshot0.get(addr)||0),hex(value)])}for(const [addr,value] of snapshot0)if(!mmio.has(addr))diffs.push([hex(addr),hex(value),"absent"]);
return {baseline,profiles:[c,e,p,c1,e1,p1].map(o=>o.trace.filter(x=>x[0]==='W').map(x=>x.slice(1))),second:{steps:[g.steps,c1.steps,e1.steps,p1.steps],counts:[c1.trace.length,e1.trace.length,p1.trace.length],geom:Array.from({length:15},(_,j)=>Number(read(R+j*4,4))),diffs,controllerWrites:c1.trace.filter(x=>x[0]==="W").map(x=>x.slice(1).map(hex)),phyWrites:p1.trace.filter(x=>x[0]==="W").map(x=>x.slice(1).map(hex))}};
}
if(require.main===module){
const fs=require('fs'),crypto=require('crypto');const blob=fs.readFileSync(process.argv[2]);if(crypto.createHash('sha1').update(blob).digest('hex')!=='26e6d5213061dde0d8cb9aceb322c4706b864365')throw Error('wrong blob');console.log(JSON.stringify(analyze(blob,{post50bc:process.argv.includes('--post50bc')||process.argv.includes('--full89dc')||process.argv.includes('--main-run')||process.argv.includes('--main-528'),mainRun:process.argv.includes('--main-run')||process.argv.includes('--main-528'),main528:process.argv.includes('--main-528'),mainComplete:process.argv.includes('--main-complete'),audit:process.argv.includes('--audit'),handoff:process.argv.includes('--handoff'),scanSamples:process.argv.includes('--scan-samples'),full89dc:process.argv.includes('--full89dc'),first89dc:process.argv.includes('--first89dc'),trainedDfi:process.argv.includes('--trained-dfi')}),null,2));

}
module.exports=analyze;

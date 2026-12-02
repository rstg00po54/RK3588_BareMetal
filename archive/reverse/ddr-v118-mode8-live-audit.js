/* Offline audit: recorded 20261201-022358 third MODE8 samples, not a
 * physical PHY model. CH2 had no third pass. Do not change the firmware. */
function audit(blob,source){
 const raw=[
 [0x1df01d7,0x1df01cf,0x1cf01cf,0x1cf01d7,0x1d701d7,0x1df01d7,0x1df01d7,0x1df01df,0x1d701d7,0xff00ff],
 [0x1d601d6,0x1ce01d6,0x1c601d6,0x1ce01ce,0x1d601d6,0x1d601d6,0x1d601d6,0x1d601d6,0x1d601d6,0xfe00fe],
 null,
 [0x1cc01c4,0x1c401cc,0x1c401cc,0x1cc01cc,0x1c401cc,0x1c401cc,0x1cc01c4,0x1d401c4,0x1cc01c4,0xfc00fc]];
 const periods=[0x202,0x1ff,null,0x1fa];
 let src=source.split("if(require.main===module)")[0];
 function edit(a,b){if(src.split(a).length!==2)throw Error("interpreter anchor changed: "+a);src=src.replace(a,b);}
 function check(ok,label){if(!ok)throw Error(label);}
 edit("let calls=[],pc=0","let mode=[],active=null,firstPulse=[],pulseBranch=[],calls=[],pc=0");
 edit("curpc=pc;const cur=pc,",`if(active&&pc===active.ret)active=null;
 if(phase==="main"&&pc===B+0x9fe4)firstPulse.push(Number(read(regs[29]+0x80n,4)));
 if(phase==="main"&&pc===B+0xaa08)pulseBranch.push(Number(read(regs[29]+0xd0n,4)));
 if(pc===B+0x41b8){active={ch:Number(regs[1]),mask:Number(regs[6]),w7:Number(regs[7]),ret:Number(regs[30]),writes:[]};mode.push(active);}
 curpc=pc;const cur=pc,`);
 edit('trace.push(["R",a,v]);return BigInt(v)',`if(active&&active.mask===24&&active.w7===0&&options.liveRaw[active.ch]&&a>=PHY+active.ch*0x10000&&a<PHY+(active.ch+1)*0x10000){
 const off=a%0x10000,j=off===0x254?9:(off-0x1f0)/12;
 if(j>=0&&j<10&&Number.isInteger(j))v=options.liveRaw[active.ch][j];
 if(off===0xb4)v=(v&~0x7ff)|options.livePeriods[active.ch];
 }trace.push(["R",a,v]);return BigInt(v)`);
 edit("mmio.set(a,Number(v));trace.push","mmio.set(a,Number(v));if(active)active.writes.push([curpc-B,a,Number(v)]);trace.push");
 edit("return {handoff:","return {mode,firstPulse,pulseBranch,handoff:");
 const f=new Function("blob","options",src+"\nreturn analyze(blob,options);");
 const o=f(blob,{post50bc:true,mainRun:true,main528:true,mainComplete:true,audit:true,liveRaw:raw,livePeriods:periods});
 check(o.rc===0&&o.returned&&o.writes===7640,"original interpreter completion");
 const result=[];
 for(const ch of [0,1,3]){
  const m=o.mode.find(x=>x.ch===ch&&x.mask===24&&x.w7===0);
  check(m&&m.writes.length===161,"third pass write count");
  const p=0xfe0c0000+ch*65536,period=periods[ch],fine=[],lo=[],hi=[];
  for(let j=0;j<10;j++){
   const a=(raw[ch][j]&1023)+(period>>1),b=((raw[ch][j]>>>16)&1023)+(period>>1);
   const expect=(a%period)|((b%period)<<16);
   for(const base of [0x880,0x8e0]){
    const w=m.writes.find(x=>x[1]===p+base+4*j);
    check(w&&w[2]===expect,"fine mismatch "+ch+"/"+j);
   }
   for(const base of [0x8b0,0x910]){
    const w=m.writes.find(x=>x[1]===p+base+4*j);
    check(w&&w[2]===raw[ch][j],"raw mismatch "+ch+"/"+j);
   }
   fine.push(expect);lo.push(a/period|0);hi.push(b/period|0);
  }
  const pack=x=>x.reduce((a,v,j)=>(a|(v<<(3*j)))>>>0,0);
  for(const [base,expect] of [[0xdd0,pack(lo)],[0xdd8,pack(lo)],[0xdd4,pack(hi)],[0xddc,pack(hi)]]){
   const w=m.writes.filter(x=>x[1]===p+base);
   check(w.length===11&&w[9][2]===expect&&w[10][2]===0,"coarse mismatch");
  }
  result.push({ch,period,fine0:fine[0],coarseLo:pack(lo),coarseHi:pack(hi),matchedSamples:10,writeCount:m.writes.length});
 }
 const shell=o.mode.filter(x=>x.mask===16&&x.w7===0);
 const shellByChannel=[0,1,2,3].map(ch=>shell.filter(x=>x.ch===ch).length);
 check(shellByChannel.every(x=>x===31)&&shell.every(x=>x.writes.length===14),"late scan shell counts "+shellByChannel);
 check(o.firstPulse.length===4&&o.firstPulse.every(x=>x===0xfffffffb),"528 first pulse branch");
 check(o.pulseBranch.length===4&&o.pulseBranch.every(x=>x===0xfffffffb),"528 pulse branch");
 return {rc:o.rc,steps:o.steps,writes:o.writes,matchedSamples:30,channels:result,shellByChannel,shellWrites:14,firstPulse:o.firstPulse,pulseBranch:o.pulseBranch};
}
if(typeof require!=="undefined"&&require.main===module){
 const fs=require("fs"),path=require("path"),crypto=require("crypto");
 const blob=fs.readFileSync(process.argv[2]||path.join(__dirname,"../../reference/rkbin/bin/rk35/rk3588_ddr_lp4_1848MHz_lp5_2400MHz_v1.18.bin"));
 if(crypto.createHash("sha1").update(blob).digest("hex")!=="26e6d5213061dde0d8cb9aceb322c4706b864365")throw Error("wrong v1.18 blob");
 console.log(JSON.stringify(audit(blob,fs.readFileSync(path.join(__dirname,"ddr-v118-second-trace.js"),"utf8")),null,2));
}
if(typeof module!=="undefined")module.exports=audit;

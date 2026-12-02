// CH0 high VREF call-level oracle with synthetic analog inputs. Not full MMIO equivalence.
function audit(blob,source){
 let src=source.split("if(require.main===module)")[0];
 function edit(a,b){if(src.split(a).length!==2)throw Error("anchor "+a);src=src.replace(a,b)}
 edit("if(off===0x3cc)v=1;if(off===0xa24",`if(off===0x3cc)v=1;if(off===0x684&&(v&6))v|=1;
if(off===0x69c||off===0x6a0){const code=(mmio.get(a-off+0x3ec)||0)&63;v=phyScan?(off===0x69c?(code>=10&&code<=30?0x140014:0x10001):0x160016):(off===0x69c?0x10001:0x20002);}
if(off===0xa24`);
 edit("options.post50bc?200000:10000","options.post50bc?1000000:10000");
 edit("let calls=[],pc=0","let phyScan=false,lateCalls=[],calls=[],pc=0");
 edit("curpc=pc;const cur=pc,",`if(phase==="main"&&pc===B+0xa590)mmio.set(PHY+0x3ec,12);if(phase==="main"&&pc===B+0xadc0)mmio.set(CTL+0x50c,45);
if(phase==="main"&&pc===B+0x3af4)phyScan=regs[4]!==0n;
if(phase==="main"&&[0x93a4,0x3af4,0xb5a4].includes(pc-B))lateCalls.push({pc:pc-B,lr:Number(regs[30])-B,args:regs.slice(0,6).map(Number)});
if(phase==="main"&&pc===B+0xb004)break;curpc=pc;const cur=pc,`);
 edit("return {handoff:","return {lateCalls,handoff:");
 const o=new Function("blob","options",src+"\nreturn analyze(blob,options);")(blob,{mainRun:true,post50bc:true,mainComplete:true,audit:true});
 if(o.error||o.stoppedAt!=="b004")throw Error(JSON.stringify({error:o.error,stop:o.stoppedAt}));
 const phy=o.lateCalls.filter(x=>x.pc===0x93a4&&x.lr===0xa5e0).map(x=>x.args[0]),dram=o.lateCalls.filter(x=>x.pc===0x93a4&&x.lr===0xae4c).map(x=>x.args[0]),end=o.lateCalls.filter(x=>x.pc===0x93a4&&![0xa5e0,0xae4c].includes(x.lr)).map(x=>x.args.slice(0,4));
 if(JSON.stringify(phy)!==JSON.stringify([166,174,183,191,199,207,216,224,232,241,249,257,266,274,285,294,302,310,318,327,335,343,351,360,368,376,385,393,404,412,421,429,437,445])||dram.length!==21||!dram.every((v,i)=>v===520-10*i)||JSON.stringify(end)!==JSON.stringify([[266,0,0,0],[420,3,1,0],[335,3,0,0],[490,3,1,0]]))throw Error("scan mismatch "+JSON.stringify({phy,dram,end}));
 const tail=o.last.slice(-5).map(x=>x.slice(0,3));
 if(JSON.stringify(tail)!==JSON.stringify([["W",0xf7010c80,0],["R",0xf700050c,45],["W",0xf700050c,90],["W",0xf7010c80,1],["R",0xf7010c84,1]]))throw Error("shadow mismatch");
 return {stop:o.stoppedAt,steps:o.steps,phy,dram,end,tail};
}
if(require.main===module){const fs=require("fs"),path=require("path"),crypto=require("crypto");const b=fs.readFileSync(process.argv[2]||path.join(__dirname,"../../reference/rkbin/bin/rk35/rk3588_ddr_lp4_1848MHz_lp5_2400MHz_v1.18.bin"));if(crypto.createHash("sha1").update(b).digest("hex")!=="26e6d5213061dde0d8cb9aceb322c4706b864365")throw Error("wrong blob");console.log(JSON.stringify(audit(b,fs.readFileSync(path.join(__dirname,"ddr-v118-second-trace.js"),"utf8")),null,2));}
module.exports=audit;

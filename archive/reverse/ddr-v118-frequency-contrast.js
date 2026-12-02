// Offline instruction checkpoint contrast; not a physical PHY simulation.
function audit(blob,source){
 let src=source.split("if(require.main===module)")[0];
 function edit(a,b){if(src.split(a).length!==2)throw Error("changed interpreter anchor "+a);src=src.replace(a,b)}
 edit("let calls=[],pc=0","let passes=[],calls=[],pc=0");
 edit("curpc=pc;const cur=pc,",'if(phase==="main"&&pc===B+0x41b8)passes.push({ch:Number(regs[1]),freq:Number(read(regs[3]+0x1b0n,4)),mask:Number(regs[6]),w7:Number(regs[7]),caller:Number(regs[30])-B});curpc=pc;const cur=pc,');
 edit("return {handoff:","return {passes,handoff:");
 const f=new Function("blob","options",src+"\nreturn analyze(blob,options);");
 const results=[];
 for(const fixed of [false,true]){
 const o=f(blob,{mainRun:true,post50bc:true,main528:fixed,stopAt:0xaa68,audit:true});
 if(o.stoppedAt!=="aa68"||!o.passes||o.passes.length!==9)throw Error("unexpected checkpoint "+JSON.stringify({fixed,error:o.error,stop:o.stoppedAt}));
 const first=o.passes.slice(0,8),second=o.passes[8];
 if(!first.every((p,j)=>p.freq===528&&p.ch===(j>>1)&&p.mask===(j%2?8:16)&&p.w7===1))throw Error("first training");
 if(second.ch!==0||second.freq!==(fixed?528:1848)||second.mask!==24||second.w7!==1)throw Error("second training");
 const before=o.checkpoints.find(x=>x.pc==="aa04"),after=o.checkpoints.find(x=>x.pc==="aa68");
 results.push({fixed,firstFrequency:528,secondFrequency:second.freq,firstCalls:first.length,secondCall:second,secondDispatchWrites:after.writes-before.writes,stop:o.stoppedAt});
 }
 return results;
}
if(typeof require!=="undefined"&&require.main===module){
 const fs=require("fs"),path=require("path"),crypto=require("crypto");
 const blob=fs.readFileSync(process.argv[2]||path.join(__dirname,"../../reference/rkbin/bin/rk35/rk3588_ddr_lp4_1848MHz_lp5_2400MHz_v1.18.bin"));
 if(crypto.createHash("sha1").update(blob).digest("hex")!=="26e6d5213061dde0d8cb9aceb322c4706b864365")throw Error("wrong v1.18 blob");
 console.log(JSON.stringify(audit(blob,fs.readFileSync(path.join(__dirname,"ddr-v118-second-trace.js"),"utf8")),null,2));
}
if(typeof module!=="undefined")module.exports=audit;

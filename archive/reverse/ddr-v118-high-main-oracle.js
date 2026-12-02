// Original default-frequency main replay to pre-handoff. Scripted PHY/DFS acknowledgements, NOT physical proof.
function audit(blob,source,vrefSource,complete=false){
 const replace=(s,a,b)=>{if(!s.includes(a))throw Error("unexpected source anchor: "+a);return s.replace(a,b)};
 let src=vrefSource.slice(0,vrefSource.indexOf(' const phy=o.lateCalls'));
 src=replace(src,'if(phase==="main"&&pc===B+0xa590)mmio.set(PHY+0x3ec,12);if(phase==="main"&&pc===B+0xadc0)mmio.set(CTL+0x50c,45);','if(phase==="main"&&pc===B+0xa590)for(let ch=0;ch<4;ch++)mmio.set(PHY+ch*65536+0x3ec,12);if(phase==="main"&&pc===B+0xadc0)for(let ch=0;ch<4;ch++)mmio.set(CTL+ch*0x1000000+0x50c,45);');
 src=replace(src,'if(phase==="main"&&pc===B+0xb004)break;',complete?'':'if(phase==="main"&&pc===B+0xb92c)break;');
 src=replace(src,'if(o.error||o.stoppedAt!=="b004")throw Error(JSON.stringify({error:o.error,stop:o.stoppedAt}));','');
 src+=' return o;\n}';
 let base=replace(source,'if(off===0x10c84)v=1;','if(off===0x10b88)v=0x36000000;\nif(off===0x10c84)v=1;');
 base=replace(base,'if(off===0x10014)v=curpc-B===0x9a34?0:1;','if(off===0x10014)v=curpc-B===0x9a34?0:[0x7b68,0x7b7c].includes(curpc-B)?0x23:1;');
 base=replace(base,'if(off===0x10514)v=(curpc-B===0x29c0)?0:1;','if(off===0x10514)v=(curpc-B===0x29c0||(curpc-B>=0x7a00&&curpc-B<0x8000&&(mmio.get(base+0x10510)&0x20)))?0:1;');
 const o=new Function("blob","source",src+"\nreturn audit(blob,source);")(blob,base);
 if(o.error)throw Error(o.error);
 if(!complete&&(o.stoppedAt!=="b92c"||o.steps!==440710||o.writes!==23690))throw Error("unexpected pre-handoff checkpoint");
 if(complete&&(!o.returned||o.rc!==0||o.steps!==441342||o.writes!==23708||o.reads!==35674))throw Error("unexpected final return "+JSON.stringify({rc:o.rc,returned:o.returned,steps:o.steps,writes:o.writes,reads:o.reads}));
 const resumes=o.calls.filter(x=>x.pc===0xb164&&x.to===0xcd78);
 if(resumes.length!==4||!resumes.every((x,i)=>Number.parseInt(x.args[1],16)===i))throw Error("channel resume mismatch");
 return {rc:o.rc,stop:o.stoppedAt,returned:o.returned,steps:o.steps,writes:o.writes,reads:o.reads,resumes:resumes.map(x=>({ch:Number.parseInt(x.args[1],16),writes:x.writes,steps:x.steps})),checkpoints:o.checkpoints.map(x=>({pc:x.pc,writes:x.writes,freq:x.paramFreq})),tail:o.last};
}
if(require.main===module){const fs=require("fs"),path=require("path"),crypto=require("crypto");const b=fs.readFileSync(process.argv.slice(2).find(a=>!a.startsWith("--"))||path.join(__dirname,"../../reference/rkbin/bin/rk35/rk3588_ddr_lp4_1848MHz_lp5_2400MHz_v1.18.bin"));if(crypto.createHash("sha1").update(b).digest("hex")!=="26e6d5213061dde0d8cb9aceb322c4706b864365")throw Error("wrong blob");console.log(JSON.stringify(audit(b,fs.readFileSync(path.join(__dirname,"ddr-v118-second-trace.js"),"utf8"),fs.readFileSync(path.join(__dirname,"ddr-v118-high-vref-oracle.js"),"utf8"),process.argv.includes("--complete")),null,2));}
module.exports=audit;

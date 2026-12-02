// Original b004..b164 CH0, same two synthetic models as native delay regression.
function auditDelay(blob,source,prior){
 const cut=prior.indexOf(' const phy=o.lateCalls');if(cut<0)throw Error("prior oracle anchor");
 let src=prior.slice(0,cut);
 function edit(a,b){if(src.split(a).length!==2)throw Error("anchor "+a);src=src.replace(a,b);}
 edit('if(phase==="main"&&pc===B+0xb004)break;',`if(phase==="main"&&pc===B+0xb004){segstart=trace.length;const t=Number(read(0xff016b10+0x230,8));timing=[Number(read(t+0x44,4)),Number(read(t+0x1ec,4))];}if(phase==="main"&&pc===B+0xb164)break;`);
 edit('let phyScan=false,lateCalls=[],calls=[],pc=0','let segstart=0,timing=[],phyScan=false,lateCalls=[],calls=[],pc=0');
 edit('return {lateCalls,handoff:','return {timing,segment:v.trace.slice(segstart),lateCalls,handoff:');
 edit('o.stoppedAt!=="b004"','o.stoppedAt!=="b164"');src+=' return o;\n}';
 const results=[];
 const expected=[0x10200,0x18200,0x20200,0x28200,0x30200,0x38200,0xa00,0x1200,0x28200,0x30200,0x38200,0x2200,0x2a00,0x3200,0x3a00,0x20200];
 for(const positive of [false,true]){
  const o=new Function("blob","source",src.replace("mainComplete:true,audit:true","mainComplete:true,audit:true,scanSamples:"+positive)+"\nreturn audit(blob,source);")(blob,source);
  let hash=2166136261;for(const [rw,a,v] of o.segment)for(const x of [rw==="W"?1:0,a,v])hash=Math.imul(hash^x,16777619)>>>0;
  const last=Array.from({length:16},(_,i)=>o.segment.filter(x=>x[0]==="W"&&x[1]===0xfe0c0b00+4*i).at(-1)[2]),writes=o.segment.filter(x=>x[0]==="W").length;
  if(o.segment.length!==2073||writes!==768||hash!==(positive?0x8a2677f4:0xa99f7a24)||JSON.stringify(o.timing)!=="[19,16]"||!last.every((v,i)=>v===(positive?expected[i]:0x200)))throw Error("native trace mismatch");
  results.push({positive,steps:o.steps,events:o.segment.length,writes,hash:hash.toString(16),last});
 }
 return results;
}
if(require.main===module){const fs=require("fs"),path=require("path"),crypto=require("crypto");const b=fs.readFileSync(process.argv[2]||path.join(__dirname,"../../reference/rkbin/bin/rk35/rk3588_ddr_lp4_1848MHz_lp5_2400MHz_v1.18.bin"));if(crypto.createHash("sha1").update(b).digest("hex")!=="26e6d5213061dde0d8cb9aceb322c4706b864365")throw Error("wrong blob");console.log(JSON.stringify(auditDelay(b,fs.readFileSync(path.join(__dirname,"ddr-v118-second-trace.js"),"utf8"),fs.readFileSync(path.join(__dirname,"ddr-v118-high-vref-oracle.js"),"utf8")),null,2));}
module.exports=auditDelay;

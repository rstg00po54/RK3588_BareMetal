// Original 93a4 with scripted MR command acknowledgements, no physical PHY.
function audit(blob,source){
 let src=source.split("if(require.main===module)")[0].replace('if(options.score){',`if(options.setVref){
const q=options.setVref;write(B+0x12610,H,8);write(B+0x125e0,H+0x800,8);write(H+0x800,R,8);write(B+0x125f0,T,8);
q.table.forEach((x,j)=>write(T+j*2,x,2));write(R+0x1b4,q.type,4);
let ctl=CTL+q.ch*0x1000000,phy=PHY+q.ch*0x10000;write(H+32*q.ch,ctl,8);write(H+32*q.ch+8,phy,8);mmio.set(phy+0x3ec,q.seed);mmio.set(phy+0x50,0x234567);const a=call(0x93a4,[q.value,q.rank,q.dram,q.ch],"setVref");return {rc:a.rc,trace:a.trace};
}
if(options.score){`).replace('if((options.full89dc||options.mainRun)&&','if((options.full89dc||options.mainRun||options.setVref)&&').replace('let v=mmio.get(a)||0;if(a===CTL','let v=mmio.get(a)||0;if(options.setVref&&a>=CTL&&a<CTL+0x4000000&&((a-CTL)%0x1000000)===0x10080)v&=0x7fffffff;if(a===CTL');
 const f=new Function("blob","options",src+"\nreturn analyze(blob,options);");
 const table=[166,174,183,191,199,207,216,224,232,241,249,257,266,274,285,294,302,310,318,327,335,343,351,360,368,376,385,393,404,412,421,429,437,445,454,462,470,478,487,495,503,512,523,531,539,548,556,564,572,580,589,597,605,614,622,630,641,650,658,666,675,683,691,699];
 const mix=(h,v)=>Math.imul(h^v,16777619)>>>0;let total=2166136261,events=0;
 for(let k=0;k<256;k++){
 const dram=(k>>1)&1, q={table,type:7+(k&1),dram,ch:(k>>2)&3,rank:[0,1,3][(k>>4)%3],value:(k*47)%801,seed:(0xabcd1234^k)>>>0};
 const o=f(blob,{post50bc:true,setVref:q});if(o.trace.length!==(dram?14:7))throw Error("event count");
 let h=2166136261;for(const [rw,a,v] of o.trace){h=mix(mix(mix(h,rw==="W"?1:0),a),v)}
 total=mix(mix(total,o.rc),h);events+=o.trace.length;
 }
 if(total!==0x9371c683||events!==2688)throw Error("native digest mismatch "+total.toString(16));
 return {cases:256,events,fnv:total.toString(16)};
}
if(require.main===module){const fs=require("fs"),path=require("path"),crypto=require("crypto");const b=fs.readFileSync(process.argv[2]||path.join(__dirname,"../../reference/rkbin/bin/rk35/rk3588_ddr_lp4_1848MHz_lp5_2400MHz_v1.18.bin"));if(crypto.createHash("sha1").update(b).digest("hex")!=="26e6d5213061dde0d8cb9aceb322c4706b864365")throw Error("wrong blob");console.log(audit(b,fs.readFileSync(path.join(__dirname,"ddr-v118-second-trace.js"),"utf8")));}
module.exports=audit;

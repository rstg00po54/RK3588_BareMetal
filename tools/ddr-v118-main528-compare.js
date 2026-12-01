// Compare the continuous native mock from initial map clear through finalization.
// A normalized match is not raw equivalence and not hardware validation.
const fs=require('fs'),cp=require('child_process'),path=require('path'),os=require('os'),crypto=require('crypto');
function normalize(raw){
 if(raw.length!==7692)throw Error('unexpected native count: '+raw.length);
 const excluded=new Set();
 function omit(start,expected){for(let j=0;j<expected.length;j++){
  const k=start+j;if(excluded.has(k)||raw[k][0]!==expected[j][0]||raw[k][1]!==expected[j][1])throw Error('unexpected extra write at '+k);
  excluded.add(k);
 }}
 for(let ch=0;ch<4;ch++){
  const c=0xf7010000+ch*0x1000000,p=0xfe0c0000+ch*0x10000;
  const mr=[[c+0x80,0x01000030],[c+0x80,0x11],[c+0x84,0xc00],[c+0x80,0x80000011]];
  const start=ch===0?762:1044+(ch-1)*278,n=ch===0?282:278;
  omit(start+84,mr);
  omit(start+n-19,[[p+4,0x30000020],[p+0x10,0x200],[p+0x50,0x01000000],[p+0x50,0],[p+0x10,0]]);
  omit(2654+245*ch+84,mr);
 }
 return {writes:raw.filter((_,j)=>!excluded.has(j)),excluded:[...excluded].sort((a,b)=>a-b)};
}
function main(){
 const rawMode=process.argv.includes('--vendor-trace');
 const blobPath=process.argv.slice(2).find(a=>a!=='--vendor-trace');
 const root=path.resolve(__dirname,'..'),blob=fs.readFileSync(blobPath||path.join(root,'reference/rkbin/bin/rk35/rk3588_ddr_lp4_1848MHz_lp5_2400MHz_v1.18.bin'));
 if(crypto.createHash('sha1').update(blob).digest('hex')!=='26e6d5213061dde0d8cb9aceb322c4706b864365')throw Error('wrong blob');
 const analyze=require('./ddr-v118-second-trace.js'),dir=fs.mkdtempSync(path.join(os.tmpdir(),'ddr528-main-'));
 try{
  const exe=path.join(dir,'trace');
  const files=['trace_main528.c','first528.c','probe528.c','second528.c','second528_plan.c','ctl528.c','phy528.c','dfi_fragments.c','freq528.c','ca_scan.c','train528.c','train528_mode8.c','lp4x_geometry.c','post528_50bc.c','post528_recovered.c','post528_scheduler.c','posttrain.c','post528_walk.c','post528_late_channel.c','post528_scan_boundary.c','post528_scan_score.c','post528_scan_sweep.c','map528.c','post528_finalize.c','post528_late.c'].map(f=>path.join(root,'boot/ddr_cold',f));
  cp.execFileSync(process.env.CC||'cc',['-std=c11','-O2','-Wall','-Wextra','-Werror','-DDDR528_TRACE_FULL',...(rawMode?['-DDDR528_VENDOR_TRACE']:[]),...files,'-o',exe],{stdio:'inherit'});
  for(const model of [0,1]){
   const ref=analyze(blob,{post50bc:true,mainRun:true,main528:true,mainComplete:true,scanSamples:!!model});
   if(!ref.returned||ref.rc!==0||ref.writes!==7640)throw Error('unexpected original path');
   const raw=cp.execFileSync(exe,[String(model)],{encoding:'utf8'}).trim().split('\n').map(s=>s.split(' ').map(x=>parseInt(x,16)));
   const n=rawMode?{writes:raw,excluded:[]}:normalize(raw),e=ref.allWrites;let j=0;
   while(j<n.writes.length&&j<e.length&&n.writes[j][0]===e[j][0]&&n.writes[j][1]===e[j][1])j++;
   const ok=j===n.writes.length&&j===e.length;
   console.log(JSON.stringify({model,rawMode,original:e.length,nativeRaw:raw.length,excluded:n.excluded.length,nativeNormalized:n.writes.length,matched:j,firstDifference:ok?null:{index:j,original:e[j]||null,native:n.writes[j]||null}},null,2));
   if(!ok)process.exitCode=1;
  }
 }finally{fs.rmSync(dir,{recursive:true,force:true});}
}
if(require.main===module)main();
module.exports=normalize;

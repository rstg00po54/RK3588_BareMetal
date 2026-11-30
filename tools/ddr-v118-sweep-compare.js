// Compare both recovered late PHY sweeps, including middle shell, against
// continuous original fixed-board CH0 trace for two scripted sample models.
const fs=require('fs'),cp=require('child_process'),path=require('path'),os=require('os'),crypto=require('crypto');
const root=path.resolve(__dirname,'..');
const blob=fs.readFileSync(process.argv[2]||path.join(root,'reference/rkbin/bin/rk35/rk3588_ddr_lp4_1848MHz_lp5_2400MHz_v1.18.bin'));
if(crypto.createHash('sha1').update(blob).digest('hex')!=='26e6d5213061dde0d8cb9aceb322c4706b864365')throw Error('wrong blob');
const analyze=require('./ddr-v118-second-trace.js'),dir=fs.mkdtempSync(path.join(os.tmpdir(),'ddr528-sweep-'));
try{
 const exe=path.join(dir,'trace');
 const files=['post528_scan_sweep.c','post528_scan_boundary.c','post528_scan_score.c','posttrain.c','test_post528_scan_sweep.c'].map(x=>path.join(root,'boot/ddr_cold',x));
 cp.execFileSync(process.env.CC||'cc',['-std=c11','-O2','-Wall','-Wextra','-Werror',...files,'-o',exe],{stdio:'inherit'});
 for(const model of [0,1]){
  const ref=analyze(blob,{post50bc:true,mainRun:true,main528:true,mainComplete:true,audit:true,scanSamples:!!model});
  if(!ref.returned||ref.rc!==0||ref.writes!==7640)throw Error('unexpected reference path');
  const calls=ref.calls;
  const first=calls.find(x=>x.pc===0xa3a4),last=calls.find(x=>x.pc===0xb6d8);
  if(!first||!last||first.writes!==3730||last.writes!==4512)throw Error('unexpected sweep boundaries');
  const expected=ref.allWrites.slice(3708,last.writes).map(r=>r.slice(0,2));
  const actual=cp.execFileSync(exe,[String(model)],{encoding:'utf8'}).split('\n').filter(x=>x.startsWith('W ')).map(x=>x.slice(2).split(' ').map(n=>parseInt(n,16)));
  let i=0;while(i<actual.length&&i<expected.length&&actual[i][0]===expected[i][0]&&actual[i][1]===expected[i][1])i++;
  const pass=i===actual.length&&i===expected.length;
  console.log(JSON.stringify({model,original:expected.length,native:actual.length,matched:i,firstDifference:pass?null:{i,original:expected[i]||null,native:actual[i]||null}},null,2));
  if(!pass)process.exitCode=1;
 }
}finally{fs.rmSync(dir,{recursive:true,force:true});}

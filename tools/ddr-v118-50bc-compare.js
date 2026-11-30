// Compare the fixed-board recovered 50bc orchestration with the
// continuous original main trace, not the isolated synthetic call.
const fs=require('fs'),cp=require('child_process'),path=require('path'),os=require('os'),crypto=require('crypto');
const root=path.resolve(__dirname,'..');
const blob=fs.readFileSync(process.argv[2]||path.join(root,'reference/rkbin/bin/rk35/rk3588_ddr_lp4_1848MHz_lp5_2400MHz_v1.18.bin'));
if(crypto.createHash('sha1').update(blob).digest('hex')!=='26e6d5213061dde0d8cb9aceb322c4706b864365')throw Error('wrong blob');
const ref=require('./ddr-v118-second-trace.js')(blob,{post50bc:true,mainRun:true,main528:true});
if(ref.stoppedAt!=='ac20')throw Error('reference not at first store');
const a=ref.checkpoints.find(x=>x.pc==='ab40'),b=ref.checkpoints.find(x=>x.pc==='ab44');
const expected=ref.allWrites.slice(a.writes,b.writes);
const dir=fs.mkdtempSync(path.join(os.tmpdir(),'ddr528-50bc-'));
try{
 const exe=path.join(dir,'trace');
 const files=['post528_50bc.c','post528_scheduler.c','post528_recovered.c','posttrain.c','dfi_fragments.c','test_post528_50bc.c'].map(x=>path.join(root,'boot/ddr_cold',x));
 cp.execFileSync(process.env.CC||'cc',['-std=c11','-O2','-Wall','-Wextra','-Werror',...files,'-o',exe],{stdio:'inherit'});
 const actual=cp.execFileSync(exe,{encoding:'utf8'}).split('\n').filter(x=>x.startsWith('W ')).map(x=>x.slice(2).split(' ').map(n=>parseInt(n,16)));
 let i=0;while(i<actual.length&&i<expected.length&&actual[i][0]===expected[i][0]&&actual[i][1]===expected[i][1])i++;
 const pass=i===actual.length&&i===expected.length;
 console.log(JSON.stringify({original:expected.length,native:actual.length,matched:i,firstDifference:pass?null:{i,original:expected[i]||null,native:actual[i]||null}},null,2));
 if(!pass)process.exitCode=1;
}finally{fs.rmSync(dir,{recursive:true,force:true});}

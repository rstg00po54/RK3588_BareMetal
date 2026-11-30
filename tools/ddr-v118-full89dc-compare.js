// Exact offline comparison of the whole original 89dc mode1 call.
const fs=require('fs'),cp=require('child_process'),path=require('path'),os=require('os'),crypto=require('crypto');
const root=path.resolve(__dirname,'..');
const blob=fs.readFileSync(process.argv[2]||path.join(root,'reference/rkbin/bin/rk35/rk3588_ddr_lp4_1848MHz_lp5_2400MHz_v1.18.bin'));
if(crypto.createHash('sha1').update(blob).digest('hex')!=='26e6d5213061dde0d8cb9aceb322c4706b864365')throw Error('wrong blob');
const analyze=require('./ddr-v118-second-trace.js');

const dir=fs.mkdtempSync(path.join(os.tmpdir(),'ddr528-full-'));
try{
const exe=path.join(dir,'trace');
for(const first89dc of [true,false]){
const ref=analyze(blob,{post50bc:true,full89dc:true,first89dc});
if(ref.rc!==0)throw Error('original returned nonzero');
const names=first89dc?['test_first528.c','first528.c']:['test_second528.c','second528.c','second528_plan.c'];
const files=[...names,'ctl528.c','phy528.c','dfi_fragments.c','freq528.c'].map(f=>path.join(root,'boot/ddr_cold',f));
cp.execFileSync(process.env.CC||'cc',['-std=c11','-O2','-Wall','-Wextra','-Werror','-DDDR528_TRACE_WRITES',...files,'-o',exe],{stdio:'inherit'});
const actual=cp.execFileSync(exe,{encoding:'utf8'}).split('\n').filter(s=>s.startsWith('W ')).map(s=>s.slice(2).split(' ').map(x=>parseInt(x,16)));
const e=ref.writes;let i=0;
while(i<e.length&&i<actual.length&&e[i][0]===actual[i][0]&&e[i][1]===actual[i][1])i++;
const pass=i===e.length&&i===actual.length;
console.log(JSON.stringify({mode:first89dc?0:1,originalInstructions:ref.steps,originalReads:ref.reads,originalWrites:e.length,nativeWrites:actual.length,matchedPrefix:i,firstDifference:pass?null:{index:i,original:e[i]||null,c:actual[i]||null}},null,2));
if(!pass)process.exitCode=1;
}
}finally{fs.rmSync(dir,{recursive:true,force:true});}

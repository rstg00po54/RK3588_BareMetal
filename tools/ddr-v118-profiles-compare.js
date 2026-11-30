// Offline exact comparison of isolated controller/PHY subroutine traces.
const fs=require('fs'),cp=require('child_process'),path=require('path'),os=require('os'),crypto=require('crypto');
const root=path.resolve(__dirname,'..');
const blob=fs.readFileSync(process.argv[2]||path.join(root,'reference/rkbin/bin/rk35/rk3588_ddr_lp4_1848MHz_lp5_2400MHz_v1.18.bin'));
if(crypto.createHash('sha1').update(blob).digest('hex')!=='26e6d5213061dde0d8cb9aceb322c4706b864365')throw Error('wrong blob');
const ref=require('./ddr-v118-second-trace.js')(blob).profiles;
const dir=fs.mkdtempSync(path.join(os.tmpdir(),'ddr528-profiles-'));
try{
const exe=path.join(dir,'trace');
const files=['trace_profiles528.c','ctl528.c','phy528.c'].map(f=>path.join(root,'boot/ddr_cold',f));
cp.execFileSync(process.env.CC||'cc',['-std=c11','-O2','-Wall','-Wextra','-Werror',...files,'-o',exe],{stdio:'inherit'});
const actual=cp.execFileSync(exe,{encoding:'utf8'}).split(/STAGE \d+\n/).slice(1).map(s=>s.split('\n').filter(x=>x.startsWith('W ')).map(x=>x.slice(2).split(' ').map(n=>parseInt(n,16))));
if(actual.length!==6||ref.length!==6)throw Error('unexpected stages');
const names=['controller0','electrical0','phy0','controller1','electrical1','phy1'];
for(let k=0;k<6;k++){
 const e=ref[k],a=actual[k];let i=0;
 while(i<e.length&&i<a.length&&e[i][0]===a[i][0]&&e[i][1]===a[i][1])i++;
 const pass=i===e.length&&i===a.length;
 console.log(JSON.stringify({stage:names[k],originalWrites:e.length,cWrites:a.length,matched:i,firstDifference:pass?null:{index:i,original:e[i]||null,c:a[i]||null}}));
 if(!pass)process.exitCode=1;
}
}finally{fs.rmSync(dir,{recursive:true,force:true});}

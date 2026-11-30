// Compare actual native C MMIO writes against original AArch64 instruction trace.
const fs=require('fs'),cp=require('child_process'),path=require('path'),os=require('os'),crypto=require('crypto');
const root=path.resolve(__dirname,'..');
const blob=fs.readFileSync(process.argv[2]||path.join(root,'reference/rkbin/bin/rk35/rk3588_ddr_lp4_1848MHz_lp5_2400MHz_v1.18.bin'));
if(crypto.createHash('sha1').update(blob).digest('hex')!=='26e6d5213061dde0d8cb9aceb322c4706b864365')throw Error('wrong blob');
const analyze=require('./ddr-v118-combined-trace.js');
const vectors=require('./ddr-v118-combined-vectors.js');
const dir=fs.mkdtempSync(path.join(os.tmpdir(),'ddr528-diff-'));
try{
const out=path.join(dir,'trace');
const files=['trace_combined528.c','train528.c','train528_mode8.c','ca_scan.c','dfi_fragments.c'].map(f=>path.join(root,'boot/ddr_cold',f));
cp.execFileSync(process.env.CC||'cc',['-std=c11','-O2','-Wall','-Wextra','-Werror',...files,'-o',out],{stdio:'inherit'});
for(const vector of vectors){
const ref=analyze(blob,vector);
const seed=ref.seedRegs.map(row=>row.map(x=>x.toString(16)).join(' ')).join('\n')+'\n';
const result=cp.execFileSync(out,{input:seed,encoding:'utf8'});
const actual=result.split('\n').filter(x=>x.startsWith('W ')).map(x=>x.slice(2).split(' ').map(n=>parseInt(n,16)));
const expected=ref.writes;
// C deliberately performs a final MR12 readback after selecting CA.
// Ignore exactly this known 4-write extra checkpoint only, at the verified boundary.
const eq=(a,b)=>a&&b&&a[0]===b[0]&&a[1]===b[1];
let i=0,j=0,extra=0;
const extraMR=[[0xf7010080,0x01000030],[0xf7010080,0x11],[0xf7010084,0xc00],[0xf7010080,0x80000011]];
while(i<expected.length&&j<actual.length){
 if(eq(expected[i],actual[j])){i++;j++;continue;}
 if(!extra&&expected[i][0]===0xfe0c0004&&i>=5&&expected[i-1][0]===0xf7010c80&&expected[i-1][1]===1&&extraMR.every((x,k)=>eq(x,actual[j+k]))){extra=4;j+=4;continue;}
 break;
}
const resultObj={vector:vector.name,originalInstructions:ref.steps,originalWrites:expected.length,cWrites:actual.length,matched:i,knownExtraCheckpointWrites:extra,firstDifference:i===expected.length&&j===actual.length?null:{originalIndex:i,cIndex:j,original:expected[i]||null,c:actual[j]||null}};
console.log(JSON.stringify(resultObj,null,2));
if(resultObj.firstDifference)process.exitCode=1;
}
}finally{fs.rmSync(dir,{recursive:true,force:true});}

// Offline original selection instruction fragment, caller supplies valid compact rows.
function audit(blob,source){
 let src=source.split("if(require.main===module)")[0];
 function edit(a,b){if(src.split(a).length!==2)throw Error("interpreter anchor changed "+a);src=src.replace(a,b)}
 edit('while(pc!==STOP){','if(label==="vrefSelect"){put(22,0xff080000n);put(24,BigInt(options.vref.ranks));put(21,BigInt(options.vref.rows.length-3));put(29,0xff080800n);write(0xff0808b8,0xff081000n,8);options.vref.rows.forEach((row,j)=>{write(0xff081000+j*12,row[0],4);for(let k=0;k<4;k++)write(0xff081004+j*12+k*2,row[k+1],2)});}\nwhile(pc!==STOP){if(label==="vrefSelect"&&pc===B+0xad28)break;');
 edit('if(options.score){','if(options.vref){const r=call(0xaf08,[],"vrefSelect");return {steps:r.steps,values:Array.from({length:options.vref.ranks},(_,j)=>Number(read(0xff080000+j*8,4)))};}\nif(options.score){');
 const f=new Function("blob","options",src+"\nreturn analyze(blob,options);");
 let dense=0,sparse=0,rejected=0,steps=0;const lines=[];
 function compare(rows,ranks){
  const o=f(blob,{vref:{ranks,rows}});
  const expected=Array.from({length:ranks},(_,r)=>{let best=0,v=0;for(let i=3;i<rows.length-3;i++){let sum=0;for(let j=i-3;j<=i+3;j++)sum+=rows[j][r*2+1]+rows[j][r*2+2];if(sum>best){best=sum;v=rows[i][0]}}return v});
  if(JSON.stringify(o.values)!==JSON.stringify(expected))throw Error("VREF mismatch "+JSON.stringify({o,expected}));steps+=o.steps;return o.values;
 }
 for(let k=0;k<256;k++){const ranks=1+k%2,n=7+k%15,rows=Array.from({length:n},(_,i)=>[420-i*10,1+(i*13+k*17)%99,1+(i*i+3*k)%75,1+(i*23+k)%80,1+(i*i+11*k)%65]);const v=compare(rows,ranks);lines.push(`${k} ${v[0]} ${v[1]||0}`);dense++;
 const compact=rows.filter((_,i)=>(i+k)%5!==0);
 if(compact.length<7){rejected++;continue;}compare(compact,ranks);sparse++;
 }
 return {dense,sparse,rejected,steps,lines};
}
if(typeof require!=="undefined"&&require.main===module){
 const fs=require("fs"),path=require("path"),crypto=require("crypto");
 const blob=fs.readFileSync(process.argv.slice(2).find(a=>!a.startsWith('--'))||path.join(__dirname,"../../reference/rkbin/bin/rk35/rk3588_ddr_lp4_1848MHz_lp5_2400MHz_v1.18.bin"));
 if(crypto.createHash("sha1").update(blob).digest("hex")!=="26e6d5213061dde0d8cb9aceb322c4706b864365")throw Error("wrong v1.18 blob");
 const o=audit(blob,fs.readFileSync(path.join(__dirname,"ddr-v118-second-trace.js"),"utf8"));
 if(process.argv.includes("--values"))console.log(o.lines.join("\n"));else{delete o.lines;console.log(JSON.stringify(o,null,2));}
}
if(typeof module!=="undefined")module.exports=audit;

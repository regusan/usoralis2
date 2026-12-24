// 同一プロセスで同じカメラと LOD のまま、方式だけを交互に切り替える。
import fs from 'node:fs';
import path from 'node:path';
import {spawn,execFileSync} from 'node:child_process';
import readline from 'node:readline';
const [binary,assets,lod,dest,width='1200',height='769',rounds='8',prefix='CAM 01']=process.argv.slice(2);
if(!dest)throw Error('usage: node compare_simd.mjs BINARY ASSETS OPAQUE_LOD OUT [W H ROUNDS CAMERA_PREFIX]');
fs.mkdirSync(dest,{recursive:true});
const buf=Buffer.alloc(20);const fd=fs.openSync(path.join(assets,'scene.bin'),'r');fs.readSync(fd,buf,0,20,0);
const nm=buf.readUInt32LE(8),nc=buf.readUInt32LE(16);let pose=null;
for(let c=0;c<nc;c++){
 const b=Buffer.alloc(136);
 fs.readSync(fd,b,0,136,20+184*nm+136*c);
 if(b.toString('utf8',0,96).startsWith(prefix)){pose='pose '+Array.from({length:10},(_,i)=>b.readFloatLE(96+4*i)).join(' ');break;}
}
fs.closeSync(fd);if(!pose)throw Error('camera not found');
const out=path.join(dest,'current.ppm'), log=path.join(dest,'renderer.log');
const logfd=fs.openSync(log,'w');
const p=spawn(path.resolve(binary),[path.resolve(assets),prefix,width,height,out,'stream'],{env:{...process.env,AK_FULL_BUFFER:'1',AK_LOD:'1',AK_LOD_ERROR:'.8',AK_LOD_NORMAL:'.12',AK_OPAQUE_LOD:path.resolve(lod),AK_OPAQUE_TARGET:'1000',AK_OPAQUE_ERROR:'.8',AK_OPAQUE_SPHERE:'1'},stdio:['pipe','pipe',logfd]});
// 共有CPUでの待ち時間とは別に、Linuxでは全描画ワーカーを含むCPU時間を記録。
let tick=0;
try {tick=Number(execFileSync('getconf',['CLK_TCK'],{encoding:'utf8'}));}catch{}
function cpuMs(){
 try{
  const stat=fs.readFileSync('/proc/'+p.pid+'/stat','utf8');
  const f=stat.slice(stat.lastIndexOf(') ')+2).split(/\s+/);
  return tick>0?1000*(Number(f[11])+Number(f[12]))/tick:null;
 }catch{return null;}
}
const exited=new Promise(resolve=>p.once('close',resolve));
const lines=readline.createInterface({input:p.stdout})[Symbol.asyncIterator]();
try{
 if((await lines.next()).value!=='READY')throw Error('renderer failed at startup: '+log);
 const modes=['scalar','avx2','avx512','fp16'], records=[];
 // 4-way balanced Latin square; warm all modes separately before recording.
 const orders=[[0,1,3,2],[1,2,0,3],[2,3,1,0],[3,0,2,1]];
 for(let n=-1;n<Number(rounds);++n){
  for(let idx of orders[(n+4)%4]){
   const mode=modes[idx],cpu0=cpuMs();p.stdin.write(pose+' '+mode+'\n');
   const reply=(await lines.next()).value;
   if(!reply||!reply.startsWith('FRAME '))throw Error('frame failed: '+reply+' '+log);
   const cpu1=cpuMs(); if(n>=0)records.push({round:n,mode,frame_ms:1000*Number(reply.split(' ')[1]),process_cpu_ms:(cpu1!==null&&cpu0!==null)?cpu1-cpu0:null});
   if(n==0)fs.copyFileSync(out,path.join(dest,mode+'.ppm'));
  }
  fs.writeFileSync(path.join(dest,'frames.json'),JSON.stringify(records,null,2));
  console.log('round',n,'completed');
 }
 for(let m of modes){
  const v=records.filter(r=>r.mode===m).map(r=>r.frame_ms).sort((a,b)=>a-b);
  console.log(m,'median ms',(v[Math.floor((v.length-1)/2)]+v[Math.floor(v.length/2)])/2,'range',v[0],v.at(-1));
 }
}finally{p.stdin.end('quit\n');await exited;fs.closeSync(logfd);}

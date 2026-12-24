import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';
import {MeshoptSimplifier as S} from './package/meshopt_simplifier.js';
await S.ready;
const base=process.argv[2],dest=process.argv[3]??'opaque_lod.bin';
const b=fs.readFileSync(path.join(base,'scene.bin'));
const meta=JSON.parse(fs.readFileSync(path.join(base,'scene_manifest.json'),'utf8'));
const nm=b.readUInt32LE(8),nt=b.readUInt32LE(12),nc=b.readUInt32LE(16);
const off=20+184*nm+136*nc;
const u=new Uint32Array(b.buffer,b.byteOffset,b.length/4), f=new Float32Array(b.buffer,b.byteOffset,b.length/4);
const triWord=off/4; const ratios=[.5,.25,.125,.0625,.03125];
const output=fs.openSync(dest,'w');
function ints(v){const x=Buffer.alloc(v.length*4);v.forEach((n,i)=>x.writeUInt32LE(n,i*4));fs.writeSync(output,x);}
function float(v){const x=Buffer.alloc(4);x.writeFloatLE(v);fs.writeSync(output,x);}
let orig=0,opaque=0,objects=0;const report=[];let totals=[0,0,0,0,0,0];
fs.writeSync(output,'AKOPLOD1');ints([nt,0,0]);
for(const ob of meta.objects){
 const count=ob.triangles,start=orig;orig+=count;
 const byMat=new Map();
 for(let i=0;i<count;i++){const m=u[triWord+25*(start+i)];if(!byMat.has(m))byMat.set(m,[]);byMat.get(m).push(i);}
 if([...byMat.keys()].some(m=>meta.materials[m].flags&1)){if([...byMat.keys()].some(m=>!(meta.materials[m].flags&1)))throw Error('mixed water and opaque');continue;}
 const all=ratios.map(()=>({groups:[],error:0,faces:0}));
 for(const [m,tris] of byMat){
  const verts=[],attrs=[],corner=[],ids=[],map=new Map();
  for(const t of tris)for(let c=0;c<3;c++){
   const q=triWord+25*(start+t)+1+c*8;
   const words=u.subarray(q,q+8);
   const key=Array.from(words,x=>x===0x80000000?0:x).join(',');
   let id=map.get(key);
   if(id===undefined){
    id=corner.length;map.set(key,id);corner.push(t*3+c);
    for(let k=0;k<3;k++)verts.push(f[q+k]);
    for(let k=3;k<8;k++)attrs.push(f[q+k]);
   }
   ids.push(id);
  }
  const idx=new Uint32Array(ids),pos=new Float32Array(verts),at=new Float32Array(attrs);
  const scale=S.getScale(pos,3);
  let prior=idx.length;
  for(let i=0;i<ratios.length;i++){
   const target=Math.max(3,Math.floor(idx.length*ratios[i]/3)*3);
   let ri=idx,error=0;
   if(idx.length>target&&scale>0){
     [ri,error]=S.simplifyWithAttributes(idx,pos,3,at,5,[1,1,1,2,2],null,target,scale*.2,['LockBorder','ErrorAbsolute']);
   }
   if(!ri.length||ri.length>idx.length||ri.length%3||!Number.isFinite(error))throw Error('bad simplification');
   const mapped=new Uint32Array(ri.length);for(let j=0;j<ri.length;j++)mapped[j]=corner[ri[j]];
   all[i].groups.push(mapped);all[i].faces+=mapped.length/3;all[i].error=Math.max(all[i].error,error);
  }
 }
 const useful=[];let last=count;let err=0;
 for(const l of all){err=Math.max(err,l.error);if(l.faces<last){useful.push({...l,error:err});last=l.faces;}}
 ints([opaque,count,useful.length]);
 for(const l of useful){ints([l.faces]);float(l.error);for(const ar of l.groups)fs.writeSync(output,Buffer.from(ar.buffer));}
 totals[0]+=count;for(let i=0;i<all.length;i++)totals[i+1]+=all[i].faces;
 report.push({name:ob.name,opaqueStart:opaque,original:count,levels:useful.map(l=>[l.faces,l.error])});
 opaque+=count;objects++;
 if(objects%50===0)console.log(objects,opaque,totals);
}
if(orig!==nt)throw Error('manifest count mismatch');
const hdr=Buffer.alloc(8);hdr.writeUInt32LE(opaque,0);hdr.writeUInt32LE(objects,4);fs.writeSync(output,hdr,0,8,12);
fs.closeSync(output);
fs.writeFileSync(dest+'.json',JSON.stringify({sourceSha256:crypto.createHash('sha256').update(b).digest('hex'),triangles:nt,opaque,objects,totals,report},null,2));
console.log({objects,opaque,totals});

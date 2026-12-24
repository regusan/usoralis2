import os,struct,subprocess,sys,hashlib,json,shutil
from pathlib import Path
mode=sys.argv[1] # captured or timing
asset=Path(sys.argv[2]).resolve()
lod=Path(sys.argv[3]).resolve()
exe=Path(sys.argv[4]).resolve()
with open(asset/'scene.bin','rb') as f:
 f.seek(8);nm,nt,nc=struct.unpack('<3I',f.read(12));f.seek(nm*184,1)
 cams={}
 for i in range(nc):
  a=struct.unpack('<96s10f',f.read(136));cams[a[0].split(b'\0')[0].decode().split('|')[0].strip()]=a[1:]
env=dict(os.environ,AK_FULL_BUFFER='1',AK_EMPTY_PIXEL_CULL='1',AK_LOD='1',AK_LOD_ERROR='.8',AK_LOD_NORMAL='.12',AK_OPAQUE_LOD=str(lod),AK_OPAQUE_TARGET='1000',AK_OPAQUE_ERROR='.8',AK_OPAQUE_SPHERE='1',AK_PROJECT='avx512',AK_TONE='fp16')
if mode=='captured':env['AK_CAPTURE_VIS']=str(Path('raw').resolve())
else:env.pop('AK_CAPTURE_VIS',None)
policies=[('scalar',8),('avx2',8),('avx512',8),('avx512',16),('avx512',1)] if mode=='captured' else [('scalar',8),('avx2',8),('avx512',8),('avx512',16),('avx512',1)]
for n,w,h in [('240',240,240),('1200',1200,769)]:
 with open(f'{mode}-{n}.log','w') as log:
  p=subprocess.Popen([str(exe),str(asset),'CAM 01',str(w),str(h),f'frame-{n}.ppm','stream'],env=env,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=log,text=True)
  results=[]
  try:
   assert p.stdout.readline().strip()=='READY'
   def cmd(s):p.stdin.write(s+'\n');p.stdin.flush();return p.stdout.readline().strip()
   views=['CAM 01'] if n=='240' or mode=='timing' else ['CAM 01','CAM 10']
   for cam in views:
    base=None
    for i in range(1 if mode=='captured' else 5):
     for pol,threshold in (policies if i%2==0 else policies[::-1]):
      assert cmd(f'vis {pol} {threshold}')=='VIS OK'
      ret=cmd('pose '+' '.join(map(str,cams[cam])));assert ret.startswith('FRAME')
      result={'view':cam,'cycle':i,'mode':pol,'threshold':threshold,'seconds':float(ret.split()[1])}
      print(mode,n,cam,i,pol,threshold,ret,flush=True)
      if mode=='captured':
       tag=f'{n}-{cam.replace(" ","")}-{pol}-{threshold}'
       files=[Path(f'frame-{n}.ppm')]+[Path('raw'+s) for s in ['.main.vis','.main.depth','.reflection.vis','.reflection.depth']]
       hashes=[hashlib.sha256(f.read_bytes()).hexdigest() for f in files]
       result['hashes']=hashes
       if base is None:base=hashes
       result['match']=base==hashes
       print('BIT_EXACT',tag,base==hashes,flush=True)
       if base!=hashes:
        for f in files:shutil.copyfile(f,tag+'-'+f.name)
      results.append(result)
  finally:
   p.stdin.write('quit\n');p.stdin.flush();assert p.wait()==0
  Path(f'{mode}-{n}.json').write_text(json.dumps(results,indent=2))

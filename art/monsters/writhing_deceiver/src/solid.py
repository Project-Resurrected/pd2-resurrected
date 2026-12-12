import sys, json,struct,numpy as np
from scipy import ndimage as nd
from skimage.measure import marching_cubes
for name in sys.argv[1:]:
 p='parts/'+name
 with open(p+'.glb','rb') as f:
  f.seek(12);n=struct.unpack('<I',f.read(4))[0];f.read(4);d=json.loads(f.read(n));f.read(8)
  a=next(a for a in d['accessors'] if a['type']=='VEC3')
  f.seek(d['bufferViews'][a['bufferView']]['byteOffset'],1)
  v=np.fromfile(f,'<f4',a['count']*3).reshape(-1,3)
 print(name,len(v),v.min(0),v.max(0),flush=True)
 res=430 if name=='body' else 320
 offset=v.min(0)-6/res
 q=np.rint((v-offset)*res).astype('int32');shape=q.max(0)+7
 m=np.zeros(shape,bool);m[tuple(q.T)]=True
 shell=nd.binary_dilation(m,iterations=2)
 fill=nd.binary_fill_holes(shell)
 print('fill',m.sum(),shell.sum(),fill.sum(),flush=True)
 if fill.sum()<shell.sum()*1.4:
  shell=nd.binary_dilation(shell,iterations=2)
  for axis in range(3):
   sheets=np.moveaxis(shell,axis,0)
   for sheet in sheets:sheet[:]=nd.binary_fill_holes(sheet)
  fill=nd.binary_fill_holes(shell)
  fill=nd.binary_erosion(fill,iterations=2)
 fill=nd.binary_erosion(fill,iterations=2)
 if name=='body':
  x,y,z=np.ogrid[tuple(slice(int(n)) for n in shape)]
  x=x/res+offset[0];y=y/res+offset[1];z=z/res+offset[2]
  X=.766*x+.643*y;Y=-.643*x+.766*y
  cut=((y<-.116)&(z>.04)&(z<.36)&(x>-.152))|((z>.346)&(x>-.084)&(x<.136)&(y<.032)&(y>-.099))
  cut|=(z<.36)&(z>.32)&(x>-.07)&(x<.117)&(y<-.055)
  cut|=(z<-.026)&(z>-.164)&((X<-.137)|(X>.15))
  # Close thin scales on the pauldron without closing finger gaps.
  box=np.s_[int((-.151-offset[0])*res):int((.238-offset[0])*res),int((-.106-offset[1])*res):int((.244-offset[1])*res),int((.118-offset[2])*res):int((.414-offset[2])*res)]
  q=fill[box]
  thick=nd.binary_dilation(q,iterations=8)
  q |= nd.binary_erosion(nd.binary_fill_holes(thick),iterations=7)
  fill[cut]=False
 lab,n=nd.label(fill);cnt=np.bincount(lab.ravel());idx=cnt[1:].argmax()+1
 print('components',n,sorted(cnt[1:],reverse=True)[:6],flush=True)
 field=nd.gaussian_filter((lab==idx).astype('f'),1.05)
 v,f,_,_=marching_cubes(field,.46,allow_degenerate=False)
 np.savez(p+'-solid.npz',v=v/res+offset,f=f[:,::-1])

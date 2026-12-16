from pathlib import Path
import numpy as np,struct,json
from assetkit.monster3d.author import palette
from assetkit.formats import dcc
from PIL import Image
base=Path('stage/data/global/monsters/$1')
assert (base/'cof/palshift.dat').read_bytes()==bytes(range(256))*8
pal=palette('act1');rows=[];n=0
for mode,m in json.load(open('monster.json'))['modes'].items():
 b=struct.unpack_from('<iiii',(base/f'cof/$1{mode.lower()}hth.cof').read_bytes(),8)
 dirs=dcc.decode((base/f'tr/$1trlit{mode.lower()}hth.dcc').read_bytes())
 assert len(dirs)==8
 frames=[];boxes=[]
 for d in dirs:
  seq=[]
  for x,y,w,h,px in d[4]:
   a=np.frombuffer(px,np.uint8).reshape(h,w)
   assert 0<a.max()<=224
   boxes.append((x,x+w,y,y+h));n+=1
   tile=np.zeros((320,288),np.uint8);tile[220+y:220+y+h,144+x:144+x+w]=a
   seq.append(tile)
  frames.append(seq)
 bb=np.array(boxes);assert b==(bb[:,0].min(),bb[:,1].max(),bb[:,2].min(),bb[:,3].max())
 A=np.array(frames);q=np.isin(A,[147,149,150,151,152,153,154,158,161,162,163,164]).sum((0,2,3))
 print(mode,b,'blue pixels by frame',q.tolist())
 if mode in ('NU','WL'):
  z=np.abs(np.diff(pal[A].astype('i'),axis=1,prepend=pal[A[:,-1:]].astype('i'))).mean((2,3,4))
  print('seam / mean by dir',(z[:,0]/z.mean(1)).round(2))
 if mode=='DT':dt=A[:,-1]
 if mode=='DD':assert np.array_equal(dt,A[:,0]);print('DT19 DD0 unequal DCC pixels',np.count_nonzero(dt!=A[:,0]))
 f=int(next(iter(m.get('events',{})),m['frames']//2))
 u=np.hstack(A[:,f]);rgb=pal[u];rgb[u==0]=[32,32,36];rows.append(rgb)
print(n,'frames')
Image.fromarray(np.vstack(rows)).save('review/4/legacy_full.png')

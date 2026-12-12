from PIL import Image
import sys,numpy as np
from pathlib import Path
from scipy.ndimage import distance_transform_edt
n=sys.argv[1]
p=Path('maps')/n
def read(k):return np.asarray(Image.open(p/(k+'.png')).convert('RGB'))/255.
a=read('albedo');o=read('calibrated');normal=read('normal')
covered=a.max(2)>.005
# Preserve the generators' metal gradient only on exposed bright metal, never on the red organic surfaces.
r,g,b=a.transpose(2,0,1)
if n in ['body','head']:
 o[:,:,2]=0
 o[:,:,1]=np.clip(o[:,:,1]*.65,.405,.705)
else:
 o[:,:,2]*=np.clip(1.7-(r-b)*5,0,1)
 o[:,:,1]=np.clip(o[:,:,1],.37,.695)
# Fill bake misses and pad island edges for mips with the nearest valid texel.
dist,idx=distance_transform_edt(~covered,return_indices=True)
fix=(dist>0)&(dist<18)
for k,t in [('albedo',a),('orm',o),('normal',normal)]:
 t[fix]=t[tuple(idx[:,fix])]
 if k=='albedo':(p/'source.png').write_bytes((p/'albedo.png').read_bytes())
 Image.fromarray(np.rint(255*t).astype('uint8')).save(p/(k+'.png'))
print(n,'p10/50/90',np.percentile(o[covered],[10,50,90],axis=0))

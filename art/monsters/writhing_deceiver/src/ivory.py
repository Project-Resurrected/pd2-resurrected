import numpy as np
from PIL import Image,ImageDraw
from scipy import ndimage
from pathlib import Path
p=Path('maps/head/albedo.png')
base=p.with_name('untinted.png')
if not base.exists():base.write_bytes(p.read_bytes())
a=np.asarray(Image.open(base).convert('RGB'),float)
mask=Image.new('L',(1024,1024));d=ImageDraw.Draw(mask)
for tri in np.load('horns.npy'):d.polygon([(x*1024,(1-y)*1024) for x,y in tri],fill=255)
w=ndimage.gaussian_filter(ndimage.maximum_filter(np.array(mask,dtype=float),7),2)/255
# Rank match the horn to the interior of the B sheet's unbroken horn.
ref=np.array(Image.open('concept/B.png').convert('RGB'),float)
col=np.vstack([ref[y-3:y+4,x-3:x+4].reshape(-1,3) for x,y in [(363,286),(379,273),(404,251),(427,228),(437,207),(440,186),(335,311)]])
col=col[col[:,1]>69]
sel=w>.01
v=a[sel];rank=np.argsort(np.argsort(v.mean(1)))/len(v)
matched=np.quantile(col,rank,axis=0)
a[sel]+=w[sel,None]*(matched-v)
Image.fromarray(a.clip(0,255).astype('uint8')).save(p)
print('horn median',np.median(v,0),np.median(matched,0))

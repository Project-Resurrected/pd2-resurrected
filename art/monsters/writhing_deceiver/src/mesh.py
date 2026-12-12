import sys,subprocess
from pathlib import Path
from scipy import ndimage
import numpy as np
from PIL import Image
for name in sys.argv[1:]:
 p=Path('parts')/name
 im=Image.open(p.with_suffix('.png')).convert('RGBA')
 ids,n=ndimage.label(np.min(np.asarray(im)[:,:,:3],axis=2)<230)
 mask=ids==np.argmax(np.bincount(ids.ravel())[1:])+1
 im.putalpha(Image.fromarray((mask*255).astype('uint8')))
 im.save(str(p)+'-mesh.png')
 subprocess.run([sys.executable,'-m','assetkit.monster3d','gen','mesh',str(p)+'-mesh.png',str(p)+'.glb','--quality','10','--seed','3267'],check=True)

import numpy as np,json,math,shutil
from pathlib import Path
from PIL import Image
from concurrent.futures import ThreadPoolExecutor
R=Path('raw4'); dest=Path('render');dest.mkdir(exist_ok=True)
cfg=json.load(open('monster.json'))
def paint(p):
 mode=p.parent.name;d=int(p.stem[1]);f=int(p.stem[4:]);mm=cfg['modes'][mode]
 phase=2*math.pi*f/mm['frames']
 fade=max(0,min(1,(13-f)/9)) if mode=='DT' else 0 if mode=='DD' else 1
 ev=int(next(iter(mm.get('events',{})),-40))
 pulse=math.exp(-((f-ev)/2.15)**2)
 im=Image.open(p).convert('RGBA');pins=json.loads(p.with_suffix('.json').read_text())
 x0,y0,x1,y1=im.getbbox()
 assert x0>2 and y0>2 and x1<im.width-2 and y1<im.height-2,p
 if fade:
  # A raised flame anchor can extend beyond the opaque silhouette.
  px,py,_=zip(*pins.values())
  x0,y0=min(x0,int(min(px))),min(y0,int(min(py)))
  x1,y1=max(x1,math.ceil(max(px))),max(y1,math.ceil(max(py)))
  box=(max(0,x0-50),max(0,y0-88),min(im.width,x1+50),min(im.height,y1+32))
  a=np.array(im.crop(box),dtype='f')/255
  rgb=a[:,:,:3];alpha=a[:,:,3]
  flame=np.zeros_like(alpha)
  for j,(n,(x,y,z)) in enumerate(pins.items()):
   eye=n.startswith('eye');hand=n.startswith('hand')
   if eye and (d not in (0,3,4) or (d==0 and n=='eye-1') or (d==3 and n=='eye1')): continue
   x-=box[0];y-=box[1]
   sl=np.s_[max(0,int(y)-82):min(int(y)+29,alpha.shape[0]),max(0,int(x)-45):min(int(x)+46,alpha.shape[1])]
   v,u=np.mgrid[sl];u=(u-x).astype('f');v=(y-v).astype('f')
   if eye:
    q=(np.exp(-((u/2.3)**2+((v-1)/1.65)**2))*fade*.92)[:,:,None]
    rgb[sl]+=q*([.47,.87,1]-rgb[sl]);continue
   large=n.startswith(('shoulder','back'))
   radius=17 if large else 8*(1+.64*pulse) if hand else 7
   h=(51 if large else 22+16*pulse if hand else 30)*(1+.14*math.sin(phase*2+j*4))*fade
   t=phase*2+j*2.38
   s=np.clip(v/max(1,h),0,1)
   w=u/radius+.32*np.sin(s*8-t)*s+.18*np.sin(s*15+t)+.42*s*math.cos(t)
   q=np.maximum(0,1-s**1.55-np.minimum(v,0)**2/radius**2-abs(w)**1.35)
   q=np.maximum(q,.79*np.maximum(0,1-1.46*s-abs(w-.84+.3*np.sin(s*10+t))*1.95-np.minimum(v,0)**2/radius**2))
   q=np.maximum(q,.72*np.maximum(0,1-1.24*s-abs(w+.8+.21*np.cos(s*17-t))*2.5-np.minimum(v,0)**2/radius**2))
   flame[sl]=np.maximum(flame[sl],q*fade)
   if hand or not large:
    front=(hand and z<pins['back'][2]+.9) or not hand
    if front:
     core=np.exp(-((u/(radius*.92))**2+(v/(radius*1.21))**2))*fade
     rgb[sl]+=core[:,:,None]*np.array([.11,.39,.71])
  color=np.stack([np.interp(flame,[0,.36,.72,1],c) for c in [[.03,.14,.39,.74],[.14,.38,.65,.91],[.48,.89,1,1]]],axis=2)
  bg=np.clip(flame*2.5,0,1)*(1-alpha)
  out=alpha+bg
  rgb[:]=(rgb*alpha[:,:,None]+color*bg[:,:,None])/np.maximum(.00001,out[:,:,None])
  alpha[:]=out
  im.paste(Image.fromarray(np.uint8(np.clip(a*255,0,255))),box)
 out=dest/mode/p.name;out.parent.mkdir(exist_ok=True)
 im.save(out,compress_level=2)
 return im.getbbox()
with ThreadPoolExecutor(6) as pool:
 for mode,m in cfg['modes'].items():
  files=sorted((R/mode).glob('*.png'));assert len(files)==8*m['frames']
  b=np.array(list(pool.map(paint,files)))
  print(mode,len(b),b.min(0)[:2],b.max(0)[2:],flush=True)
  assert b.min(0)[:2].min()>0 and (b.max(0)[2:]<[576,640]).all()
shutil.copyfile(R/'render.json',dest/'render.json')

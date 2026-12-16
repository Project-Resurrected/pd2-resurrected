from PIL import Image
from scipy import ndimage as nd
from pathlib import Path
import numpy as np
def sat(a):return np.clip(a,0,1)
def save(file,p):Image.fromarray(np.clip(p,0,255).astype('uint8')).save(file)
for n in ['cathedral','figure']:
 d=Path('parts')/n
 p=np.load(d/'pos.npy');x,y,z=p[:,:,:3].transpose(2,0,1);r=abs(x)
 def load(k):return np.array(Image.open(d/(k+'.png')).convert('RGB'),dtype='f')
 c=load('albedo');o=load('orm');m=load('normal')
 l=c.mean(2);bad=(l<9)|(l>188)
 idx=tuple(nd.distance_transform_edt(bad,return_distances=False,return_indices=True))
 for a in (c,o,m):a[bad]=a[idx][bad]
 l=c.mean(2);a,b,g=c.transpose(2,0,1)
 if n=='figure':
  cloth=((z<8.01)&(r<1.75))|((x<-.27)&(z>8.19)&(z<10.34)&(l<101)&(x>-1.77))
  trim=sat((l-72)/57)*sat((a-g-6)/17)*cloth
  hair=(z>9.49)&(r<.91)&(~cloth)&((z>11.77-.95*x*x)|((a-g<43)&((r>.29)|(y>-.36))&(z>9.8+.12*np.sin(31*x)+.06*np.cos(23*y)))|((r>.37)&(z>10.43)))
  # Normalize skin values using chroma, preserving local relief.
  fore=sat((r-1.62)/.43)
  head=sat((z-9.97)/.36)
  h=sat((a-g-42)/21)
  tone=l+head*36+fore*14+sat((z-9.7)/.33)*(1-head)*h*27
  tone+=sat((z-9.96)/.32)*sat((10.44-z)/.28)*(117-l)*.75
  tone+=sat((r-1.62)/.26)*sat((2.36-r)/.26)*(124-tone)*.85
  tone=np.where((z>9.1)&(z<10.4)&(l>162),133+(l-162)*.25,tone);skin=tone[...,None]*[1.109,.982,.904]
  silver=(np.minimum(l[...,None],135)*.96+53)*[1.052,1.015,.997]
  clothc=c*[1.07,1.09,1.14]+trim[...,None]*[28,23,15]
  hair &= (z>10.15+.075*np.sin(34*x)) | ((r>.36)&(r<.71)&(y<-.65)&(z>9.77+.16*np.sin(32*x)))
  cloth &= ~((x>0)&(z>8.05))
  clothc*=1.13
  col=np.where(cloth[...,None],clothc,np.where(hair[...,None],silver,skin))
  col[(x>0)&(z>8.41)&(z<10.12)&(r<.84)&(l<80)] *= 1.5
  # Clean the throat and collar on the original skin. Hair ends are separate sweeps.
  def mix(mask,target):
   global col
   col+=mask[...,None]*(target-col)
  collar=sat((z-9.35)/.46)*sat((10.59-z)/.34)*sat((.99-r)/.26)*sat((x+.49)/.23)
  throat=collar*sat((.4-r)/.13)
  mix(collar,(155+.24*(l-110))[...,None]*[1.11,.994,.919])
  jaw=np.exp(-((z-10.83-.34*r)/.13)**2)*sat((.41-r)/.1)*sat((-y-.52)/.2)
  shadow=np.exp(-((z-10.61-.28*r)/.105)**2)*sat((.39-r)/.1)*sat((-y-.52)/.2)
  col+=(jaw*29-shadow*28)[...,None]
  ribs=sat((z-7.94)/.34)*sat((9.99-z)/.33)*sat((.68-r)/.23)*sat((-y-.52)/.27)*sat((x+.44)/.19)
  col+=(ribs*(23+.33*(l-105)))[...,None]*[1.09,1.05,.98]
  col+=sat((r-1.56)/.69)[...,None]*[32,31,29]
  brocade=(z<7.96)&(r<1.7)
  edge=sat((l-68)/48)*brocade
  col+=brocade[...,None]*[14,15,18]+edge[...,None]*[41,33,21]
  # Double thread along the scalloped central apron, catching the raised weave.
  stitch=np.zeros_like(z)
  for tier,width in [(1.58,.52),(2.61,.66),(3.55,.61),(4.64,.58)]:
   v=z-tier-.39*(r/width)**1.65
   stitch=np.maximum(stitch,(np.exp(-(v/.038)**2)+.68*np.exp(-((v-.101)/.022)**2))*sat((width-r)/.076)*sat((-y-.14)/.21))
  col+=stitch[...,None]*[90,74,49]+brocade[...,None]*[5,6,7]
  col+=sat((r-1.39)/.5)[...,None]*[9,9,8]
  clasp=np.exp(-((x+.54)/.23)**2-((z-9.55)/.24)**2)*sat((-y-.65)/.19)
  col+=clasp[...,None]*[52,39,22]
  smooth=np.maximum.reduce([collar,hair*.81,brocade*.29])
  o[:,:,0]+=smooth*(240-o[:,:,0])
  m+=(np.array([128,128,255])-m)*(.74*smooth[...,None])
  face=sat((z-10.68)/.25)*sat((11.98-z)/.24)*sat((.47-r)/.15)*sat((-y-.44)/.22)
  col+=(face*22+fore*9+ribs*6)[...,None]
  o[:,:,0]+=face*.57*(250-o[:,:,0])
  eye=np.exp(-(((r-.185)/.072)**2+((z-11.44)/.049)**2)*.65)*(y<-.65)
  # Fingers and palms use the skin material. Wrist particles supply the fire.
  glow=np.maximum.reduce([eye*1.62,sat((z-9.47)/.63)*sat((10.55-z)/.27)*sat((r-.51)/.42)*sat((1.54-r)/.41)*.075,sat((z-8.69)/1.19)*sat((10.5-z)/.3)*sat((y+.04)/.2)*.33])
  o[:,:,1]=np.clip(o[:,:,1]*.28+np.where(cloth,151,120)-trim*69,90,226)
  o[:,:,2]=np.maximum(o[:,:,2]*.27,trim*197)
 else:
  col=(l+19)[...,None]*[1.16,1.07,.96]
  glow=(.03+.42*sat((z-11.63)/2.92))*(.35+.65*sat((l-91)/77))
  o[:,:,1]=o[:,:,1]*.3+125;o[:,:,2]*=.04
 o[:,:,0]=145+o[:,:,0]*.43
 m[m[:,:,2]<125]=[128,128,255]
 m=(m-[128,128,255])*(.48 if n=='figure' else .68)+[128,128,255]
 save(d/'calibrated.png',col);save(d/'finish.png',o);save(d/'detail.png',m);save(d/'glow.png',sat(glow*1.46)*255)
 print(n,int((eye>.45).sum()) if n=='figure' else '',flush=True)

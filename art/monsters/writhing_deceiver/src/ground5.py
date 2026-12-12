import numpy as np,json
from scipy.spatial.transform import Rotation as R
d=np.load('review/2/base.npz');v=np.load('review/4/skin.npz')['v'];a=np.load('review/4/actions.npz')
bones=json.load(open('review/4/fit.json'))['bones']
def unit(v):return v/np.linalg.norm(v)
fixed={}
for name in ['death','dead']:
 H=a[name].copy()
 for j,(h,n) in enumerate([(68,[.57495761,-.46173014,.67544728]),(65,[.07057808,-.41571554,.90675208])]):
  p=np.array(bones[h]['world'])[[0,2,1],3]*[1,-1,1]
  b=v[np.unique(d['t'][d['g']==3-j])]-p
  tip=b[np.linalg.norm(b,axis=1).argmax()]
  z=unit(n);y=unit(np.cross(z,tip));base=np.array([np.cross(y,z),y,z])
  for i,frame in enumerate(H):
   if name=='death' and i<16:continue
   M=frame[h];q=M[:3]@np.r_[p,1]
   direction=M[:3,:3]@tip
   yaw=np.arctan2(direction[1],direction[0])
   if not j:yaw=np.pi-.28*(np.pi-yaw)
   T=R.from_euler('z',yaw).as_matrix()@base
   q[2]=.006-(b@z).min()+(.006 if not j and name=="death" and 17<=i<=19 else 0)
   M[:3,:3]=T;M[:3,3]=q-T@p
 fixed[name]=H
np.savez('review/5/actions.npz',**fixed)

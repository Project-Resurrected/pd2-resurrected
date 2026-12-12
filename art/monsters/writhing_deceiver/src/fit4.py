import numpy as np,json,sys
from scipy.spatial.transform import Rotation as R
from scipy.sparse import coo_matrix,diags
from pathlib import Path
out=Path('review/4')
d=np.load('review/2/base.npz');v=np.load('review/2/pose.npy');t=d['t'];ids=[np.unique(t[d['g']==i]) for i in range(4)]
B=json.load(open('native-bind.json'));bones=B['bones']
C=np.array([[1,0,0,0],[0,0,-1,0],[0,1,0,0],[0,0,0,1]])
W=C @ np.array([b['world'] for b in bones]);P=W[:,:3,3].copy()
F=np.load(out/'native.npz');N=F['NU'][0];modes=json.load(open('monster.json'))['modes']
def rot(a):return R.from_euler('xyz',a,degrees=True).as_matrix()
def turn(a,s):return R.from_rotvec(R.from_matrix(a).as_rotvec()*s).as_matrix()
def unit(x):return x/max(np.linalg.norm(x),1e-8)
def swing(a,b):
 x,y=unit(a),unit(b);z=np.cross(x,y);return R.from_rotvec(unit(z)*np.arctan2(np.linalg.norm(z),x @ y)).as_matrix()
def move(i,x):P[i]=x
trunk=[3,4,5,6,7,8,10]
P[trunk]=[[-.22,-.04,2.88],[-.1,-.16,3.16],[.12,-.1,3.53],[.28,.06,3.98],[.27,.12,4.5],[0,-.28,4.91],[-.39,-.72,5.13]]
tail=[44,46,48,50,52,55,59,63,74,77,114]
P[tail]=[P[3],[-.46,.14,2.35],[-.21,.47,1.83],[.27,.48,1.36],[.62,.03,.91],[.32,-.65,.54],[-.4,-.86,.44],[-.95,-1.1,.35],[-.86,-1.72,.27],[-.36,-1.97,.2],[.12,-1.53,.12]]
arms=[[12,14,68],[16,18,65],[19,20,21],[22,23,24]]
P[arms[0]]=[[-.44,.01,3.61],[-1.14,-.66,3.22],[-1.685,-1.472,2.768]]
P[arms[1]]=[[.47,.19,3.61],[1.17,.64,3.37],[1.55,1.34,2.898]]
P[arms[2]]=[[-.58,.27,4.8],[-2.26,-.37,5.59],[-2.77,-1.06,6.18]]
P[arms[3]]=[[1.06,.23,4.53],[2.09,1.62,5.08],[2.29,1.8,5.88]]
active=trunk+tail+sum(arms,[])
weights=np.zeros((len(v),117))
p=v[ids[0]];x,y,z=p.T
def sm(a,b,u):
 h=np.clip((u-a)/(b-a),0,1);return h*h*(3-2*h)
def split(chain,u):
 for j,i in enumerate(chain):weights[ids[0],i]=np.maximum(0,1-abs(np.clip(u,0,len(chain)-1)-j))
split(trunk,np.interp(z,[2.83,3.2,3.6,4,4.5,4.98,5.35],[0,1,2,3,4,5,5])+sm(-.46,-.84,y)*sm(4.25,4.8,z))
a=np.interp(z,[.45,.91,1.36,1.83,2.35,2.88],[5,4,3,2,1,0])
a+=sm(.84,.46,z)*np.clip((.28-x)*1.55,0,2)
a+=sm(-1.16,-1.75,y)*(1.4+np.clip(x+.9,0,1)*3)*sm(.69,.4,z)
weights[ids[0][z<2.88]]=0
split(tail,a)
weights[ids[0][z>=2.88],44]=0
for j,chain in enumerate(arms):
 r,e,h=P[chain];s=1 if j%2 else -1
 mask=((z>4.26)&(s*x>(.68 if s<0 else 1.31))|(z>5.51)&(s*x>.78)) if j>1 else ((z>2.54)&(z<3.89)&(s*x>.49)&(s*y>-.22))
 a=np.linalg.norm(p-r,axis=1);b=np.linalg.norm(p-h,axis=1)
 u=sm(.06,.57,a)*sm(.35,.77,s*x) if j<2 else sm(abs(r[0]),abs(r[0])+.6,s*x)
 if j<2:
  u*=sm(3.93,3.56,z)*sm(2.54,2.85,z)*sm(-.14,.32,s*y)
 else:
  u=np.maximum(u,sm(5.53,5.94,z)*sm(.55,1.04,s*x))
 u*=mask
 weights[ids[0]]*=1-u[:,None]
 f=sm(-.35,.35,(p-e)@unit(h-r));g=sm(.48,.15,b) if j<2 else sm(5.7,6.22,z)
 weights[np.ix_(ids[0],chain)]=u[:,None]*np.stack([(1-f)*(1-g),f*(1-g),g],1)
edges=np.concatenate([t[:,[j,j-1]] for j in range(3)])
M=coo_matrix((np.ones(len(edges)),edges.T),shape=(len(v),)*2).tocsr();M+=M.T;M=diags(1/np.asarray(M.sum(1)).ravel())@M
for _ in range(21):weights=.3*weights+.7*(M @ weights)
for k,i in [(1,10),(2,65),(3,68)]:weights[ids[k],i]=1
for j,(r,e,h) in enumerate(arms[:2]):
 ix=ids[0][np.linalg.norm(p-P[h],axis=1)<.23];weights[ix]=0;weights[ix,h]=1
for _ in range(4):weights=.3*weights+.7*(M @ weights)
ix=weights.argsort(1)[:,-4:];wt=np.take_along_axis(weights,ix,1);wt/=wt.sum(1)[:,None]
assert np.isfinite(wt).all()
def skin(A,Q):
 return sum(b[:,None]*(Q[i]+np.einsum('ijk,ik->ij',A[i],v-P[i])) for i,b in zip(ix.T,wt.T))
A=np.tile(np.eye(3),(117,1,1));Q=P.copy()
for chain,angles in zip(arms,[[[5,8,-22],[0,-8,15],[0,0,0]],[[0,0,-19],[0,0,18],[0,0,-22]],[[0,9,1],[0,34,0],[0,14,0]],[[0,-8,0],[0,-26,0],[0,-14,0]]]):
 for i,ang in zip(chain,angles):A[i]=rot(ang)
 for i,j in zip(chain,chain[1:]):Q[j]=Q[i]+A[i]@(P[j]-P[i])
for i in [6,7,8,10,19,20,21,22,23,24]:
 T=rot([13 if i!=10 else 6,0,0]);Q[i]=P[6]+rot([13,0,0])@(Q[i]-P[6]);A[i]=T @ A[i]
v=skin(A,Q);P=Q
for i,b in enumerate(bones):
 if i not in active and i>2:P[i]=P[b['parent']]+(N[i,:3,3]-N[b['parent'],:3,3])*.4
 W[i,:3,3]=P[i];b['world']=(C.T @ W[i]).tolist()
(out/'fit.json').write_text(json.dumps(B))
np.savez(out/'skin.npz',v=v,ix=ix,wt=wt)
meanwalk=F['WL'][:-1,:,:2,3].mean(0)-N[:,:2,3]
def sample(k,f,n):
 u=f/n
 phase=f
 if k=='A1':phase=np.interp(f,[0,3,5,7,12],[0,1.55,3.45,7.35,12])
 if k=='A2':phase=np.interp(f,[0,4,6,7,8,9,10,11,12,14,17,18],[0,2,3.5,4.15,4.65,5.35,6.3,9.6,11,12.7,17,18])
 if k=='DT':phase=np.interp(f,[0,3,5,7,9,11,14,17,18],[0,1.65,3.35,4.45,5.35,7.6,10.5,16,18])
 # Sample rotations on SO(3) between native quarter-frame poses.
 frames=F[k];a=min(int(phase*4),len(frames)-2);h=phase*4-a
 D=(1-h)*frames[a]+h*frames[a+1];base=N
 D[:,:3,:3]=R.from_matrix(D[:,:3,:3]).as_matrix()
 delta=D[:,:3,3]-base[:,:3,3]
 dr=D[:,:3,:3]@np.linalg.inv(base[:,:3,:3])
 A=np.tile(np.eye(3),(117,1,1));Q=P.copy()
 gain={'WL':.95,'NU':1.03,'GH':.72,'A1':.61,'A2':.56,'DT':.66,'DD':.66}[k]
 death=k in ('DT','DD')
 down=1 if k=='DD' else sm(.6,11.8,f) if death else 0
 for i in trunk+tail+sum(arms[:2],[]):
  A[i]=turn(dr[i],gain if not death else .22)
 Q[3]+=gain*delta[3]
 if death:
  # Remove the long donor's vertical leap, keep its lateral landing and impact.
  Q[3]=P[3]+delta[3]*[.48,.12,.16]+[0,0,-1.88*down]
  for i in trunk:
   A[i]=rot([down*(42 if i<7 else 21),-down*12,down*9])@A[i]
 if k=='A2':
  flow=np.interp(f,[0,3,5,7,9,11,13,15,17,18],[0,6,17,25,0,-29,-16,-4,0,0])
  for i in trunk:
   A[i]=rot([0,0,flow*(.45 if i==10 else 1)])@A[i]
  A[10]=rot([-16*sm(6,9,f)*(1-sm(11,16,f)),0,0])@A[10]
 for a,b in zip(trunk,trunk[1:]):
  Q[b]=Q[a]+A[a]@(P[b]-P[a])
 if death:
  # Fold around the compact front loop. Roll cheek to floor with horns sideways.
  for i,seat in zip(trunk[1:],[[.06,.06,.8],[.31,-.12,.78],[.39,-.58,.88],[.18,-1.09,.91],[-.23,-1.72,.79],[-.68,-2.22,.7]]):
   Q[i]=(1-down)*Q[i]+down*(np.array(seat)+delta[i]*[.08,.028,.045])
  A[10]=rot([0,0,-26*down])@rot([0,84*down,0])@turn(dr[10],.105)
  floor=.028-((v[ids[1]]-P[10])@A[10].T)[:,2].min()
  Q[10,2]=max(floor,Q[10,2]+sm(.72,1,down)*(floor-Q[10,2]))
 for j,i in enumerate(tail):
  w=max(0,1-j/4)
  Q[i]=P[i]+w*(Q[3]-P[3])+(1-w)*delta[i]*([.35,.16,.03] if k=='WL' else [.06,.04,.01])
  A[i]=turn(dr[i],gain*(.12+.88*w))
  if j>=5:
   Q[i,2]=P[i,2]+.024
   A[i]=rot([0,0,R.from_matrix(A[i]).as_euler('xyz',degrees=True)[2]])
  if k in ('WL','A1','A2','NU'):
   # Preserve lateral phase, remap the long donor's travel to our tight return curl.
   amp={'WL':[.64,.48],'A1':[.22,.068],'A2':[.32,.21],'NU':[.19,.09]}[k]
   signal=delta[i,:2]
   if k=='WL':signal=signal-meanwalk[i]
   Q[i,:2]=P[i,:2]+w*(Q[3,:2]-P[3,:2])+(1-w)*signal*amp
  if death:
   Q[i,2]=P[i,2]+w*(Q[3,2]-P[3,2]) if j==0 else max(.41 if j<5 else .1,P[i,2]+w*(Q[3,2]-P[3,2]))
   Q[i,0]-=down*.42*np.sin(j*np.pi/5) if j<5 else 0
 for j,(r,e,h) in enumerate(arms):
  s=1 if j%2 else -1;parent=7 if j>=2 else 5
  Q[r]=Q[parent]+A[parent]@(P[r]-P[parent])
  if j>=2:
   wave=np.sin(2*np.pi*u+s*.8)
   if k not in ('NU','WL'):wave=np.sin(np.pi*u)*np.sin(2*np.pi*u+s*.8)
   if k=='NU':wave*=1.05
   if k=='WL':wave*=1.55
   if k in ('A1','A2'):wave*=2.0
   if death:wave=0 if k=='DD' else np.sin(np.pi*min(f/13,1))*1.4
   lift=sm(.5,3,f)*(1-sm(7,11,f)) if k=='A1' and j==2 else 0
   A[r]=A[7]@rot([wave*6,s*wave*6+lift*12,4*wave])
   if k=='A1' and j==2:
    # The empty claw resists the chest dive to miss the hook during its descent.
    A[r]=rot([-21*sm(2.65,3.6,f)*(1-sm(4.3,7,f)),18*sm(2.8,3.7,f)*(1-sm(4.4,7,f)),0])@A[r]
   A[e]=A[r]@rot([wave*6,0,s*wave*5]);A[h]=A[e]@rot([0,s*wave*(7 if k=="GH" else 13),0])
  else:
   Q[r]+=(delta[r]-delta[7])*.17
  Q[e]=Q[r]+A[r]@(P[e]-P[r]);Q[h]=Q[e]+A[e]@(P[h]-P[e])
  if j<2 and k in ('A1','A2'):
   chop=k=='A1';lead=(j==0)==chop
   w=sm(0,2.5 if chop else 5,f)*(1-sm(6 if chop else 10,11.8 if chop else 17,f))
   strike=sm(2.5,5.6,f) if chop else sm(5.5,9.6,f)
   if lead:
    start=np.array([s*1.32,.12,1.17]);end=np.array([-.04,-1.81,-.75] if chop else [-1.15,-1.54,.13])
    aim=start+(end-start)*strike
    direction=np.array([s*.4,-.38,.86])*(1-strike)+np.array([.39,-.82,-.54] if chop else [-.95,-.45,-.05])*strike
    if chop:
     aim+=np.array([-.93,-.79,.44])*sm(1,3,f)*(1-sm(4,5,f))
     direction+=np.array([-.29,-.32,.77])*sm(1,3,f)*(1-sm(4,5,f))
     aim+=np.array([-.27,-.61,-1.19])*sm(3,4,f)*(1-sm(4,5,f))
     direction+=np.array([-.12,-.68,-1.11])*sm(3,4,f)*(1-sm(4,5,f))
    else:
     # Clear pauldron behind, sweep below mouth, trail across before opening.
     def path(points):
      return np.array([np.interp(f,[0,3,5,6.5,8,9,10,11,12,14,17],a) for a in zip(*points)])
     aim=path([[1,.4,0],[1.4,.75,.62],[1.2,1.33,.45],[1.76,.48,.19],[1.06,-1.42,.14],[-.43,-1.85,-.15],[-1.26,-1.4,-.46],[-1.67,-.81,-.86],[-1.44,-.54,-.87],[.42,-1.44,-1.12],[1,1,-.4]])
     direction=path([[1,0,0],[.75,.53,.64],[.25,1,.47],[.97,.7,.31],[.5,-1,.05],[-.74,-.89,-.16],[-1,-.21,-.26],[-1,.15,-.4],[-.84,.17,-.43],[.42,-.91,-.33],[1,0,0]])
   else:
    aim=np.array([s*1.46,.45,-.42]);direction=np.array([s*.9,.04,-.45])
   # Grip target solves the difference between open donor talons and held steel.
   goal=Q[r]+aim
   a=P[e]-P[r];b=P[h]-P[e]
   correction=turn(swing(Q[h]-Q[r],goal-Q[r]),w*.88)
   A[r]=correction @ A[r];A[e]=correction @ A[e]
   Q[e]=Q[r]+A[r]@a;Q[h]=Q[e]+A[e]@b
   blade=np.array([-1,-1.28,-.65] if not j else [1.8,.43,-.14])
   A[h]=turn(swing(A[h]@blade,direction),w*.96)@A[h]
  if death:
   # Drop elbows first, then wrists. Direct both edges away from head.
   if j>=2:
    buckle=1 if k=='DD' else sm(.2,9,f)
    for i,l,aim in [(r,e,[1.4*s,.35,-.36]),(e,h,[s*.56,-.74,-.24])]:
     A[i]=turn(swing(A[i]@(P[l]-P[i]),aim),buckle)@A[i]
     Q[l]=Q[i]+A[i]@(P[l]-P[i])
    A[h]=turn(swing(A[h]@[0,0,1],[s,-.36,-.04]),buckle)@A[h]
   else:
    b=v[ids[3-j]]-P[h];tip=b[np.linalg.norm(b,axis=1).argmax()]
    weight=1 if k=='DD' else sm(1,10.8,f)
    A[h]=turn(swing(A[h]@tip,[s,.68,-.18]),weight)@A[h]
    floor=.025-(b @ A[h].T)[:,2].min()
    goal=Q[r]+[s*1.48,1.03,0];goal[2]=floor
    corr=turn(swing(Q[h]-Q[r],goal-Q[r]),weight)
    A[r]=corr @ A[r];A[e]=corr @ A[e]
    Q[e]=Q[r]+A[r]@(P[e]-P[r]);Q[h]=Q[e]+A[e]@(P[h]-P[e])
    Q[h,2]=max(floor,Q[h,2]+weight*(floor-Q[h,2]))
 if death:
  Q[tail[5:],2]+=.04*down
  for chain in arms[2:]:
   mask=np.isin(ix[:,3],chain)
   low=skin(A,Q)[mask,2].min()
   if low<.025:Q[chain,2]+=.025-low
 H=np.tile(np.eye(4),(117,1,1));H[:,:3,:3]=A;H[:,:3,3]=Q-np.einsum('ijk,ik->ij',A,P)
 return H
actions={}
for k,m in modes.items():
 if 'proof' in sys.argv and k!='WL':continue
 n=m['frames'];a=np.array([sample(k,i/2,n) for i in range(n*2+1)])
 if k in ['NU','WL']:a[-1]=a[0]
 if k=='DD':
  print('DD DT matrix difference',abs(a[0]-actions['death'][-1]).max())
  a[:]=a[0]
  # Carry the native impact into its DD rest with a single continuous settle.
  fall=actions['death'];start=fall[20].copy();end=a[0]
  for j in range(20,len(fall)):
   fac=1-(1-min((j-20)/10,1))**2
   for i in active:
    U,V=start[i],end[i]
    T=turn(V[:3,:3]@U[:3,:3].T,fac)@U[:3,:3]
    fall[j,i,:3,:3]=T
    fall[j,i,:3,3]=((1-fac)*U+fac*V)[:3]@np.r_[P[i],1]-T @ P[i]
  fall[30:]=end
 actions[m['clip']]=a
if 'proof' in sys.argv:actions['neutral']=actions['walk'][:1]
np.savez(out/'actions.npz',**actions)

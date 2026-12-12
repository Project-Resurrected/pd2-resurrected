import numpy as np,json,hashlib
from pathlib import Path
from assetkit.view import gr2
from assetkit.monster3d import review
D=Path('../cache/casc/95032/hd/character/enemy/clawviper1')
sk=gr2.Skeleton(gr2.load_tree((D/'skeleton/clawviper1.skeleton').read_bytes())[1]['Skeletons'][0])
data=(D/'animation/combined.animations').read_bytes()
clips=gr2.load_clips(data,sk)
C=np.array([[1,0,0,0],[0,0,-1,0],[0,1,0,0],[0,0,0,1]])
modes=json.load(open('monster.json'))['modes']
assert sk.names==[b['name'] for b in json.load(open('native-bind.json'))['bones']]
if __name__=='__main__':
 out=Path('review/3');meta={'sha256':hashlib.sha256(data).hexdigest()}; curves={};cmd=[]
 for k,m in modes.items():
  c=clips[m['clip']]; n=m['frames']; times=np.linspace(0,c.duration,n*4+1)
  poses=[gr2.pose_at(sk,c,t) for t in times]
  print(k,c.duration,poses[0].tracks,poses[0].unsupported)
  meta[k]=dict(duration=c.duration,tracks=poses[0].tracks,unsupported=poses[0].unsupported,kinds=c.kinds())
  W=C @ np.array([p.worlds for p in poses]);curves[k]=W
  if k in ('A1','A2','DT','WL','NU','DD'):
   print(np.round(W[::(4 if k.startswith('A') else max(4,n)),[3,10,68,65],:3,3].reshape(-1,12),1))
  if k=='NU':print([(i,np.round(W[0,i,:3,3],1).tolist()) for i in [4,5,6,7,8,12,14,16,18,44,48,54,60,75,114]])
  for i in range(n):cmd.append(review.render_cmd('hd/character/enemy/clawviper1.json',[str(D.parents[3])],out/('stock_'+k),'f%02d'%i,[0,8,16,40],c.name,times[i*4],1,'260x260'))
 np.savez(out/'native.npz',**curves)
 (out/'native.json').write_text(json.dumps(meta,indent=2))
 review.run_all(cmd)

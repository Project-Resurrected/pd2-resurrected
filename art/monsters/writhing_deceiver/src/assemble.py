import sys,json
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parent))
from reduce import *
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.preferences.filepaths.save_version=0
low=coll('LOD0');high=coll('HIGH');lo=[];hi=[]
def rotation(a,axis='Z'):return np.array(Matrix.Rotation(math.radians(a),3,axis))
def fit(n,v):
 if n=='body':
  p=(v@rotation(-40).T+[-.035,-.032,.495])*6.35
  for side,x,y in [(-1,-1.36,-.305),(1,1.16,.373)]:
   mask=(p[:,0]*side>.94)&(p[:,2]>2.55)&(p[:,2]<3.25)
   u=np.clip((3.24-p[mask,2])/.275,0,1)
   p[mask,:2]+=(np.array([x,y])-p[mask,:2])*(.83*u[:,None])
  return p
 if n=='head':return (v-[0,.325,-.04])@rotation(-17).T*2.45+[-.51,-.69,4.86]
 if n=='graspL':return (v-[-.262,.012,.421])@rotation(-15).T*1.82+[1.16,.37,3.018]
 if n=='grasp':return (v-[.098,-.03,.433])@rotation(12).T*1.74+[-1.365,-.312,3.008]
for n in ('body','head','graspL','grasp'):
 p=W/(n+'-pair.blend')
 if not p.exists():continue
 with bpy.data.libraries.load(str(p),link=False) as (src,dst):
  dst.objects=[n,n+'Source']
 for o in dst.objects:
  raw=o.name.endswith('Source')
  (high if raw else low).objects.link(o);(hi if raw else lo).append(o)
  o.hide_set(False);o.hide_render=False
  setcoords(o,fit(n,coords(o)))
  if not raw:
   inspect(o)
   g=o.vertex_groups.new(name='part_'+n);g.add(range(len(o.data.vertices)),1,'REPLACE')
   nt=o.data.materials[0].node_tree
   for node in nt.nodes:
    if node.type!='TEX_IMAGE' or not node.image:continue
    f=Path(node.image.filepath).name
    if f in ('metal.png','roughness.png'):
     from_name='metal-final.png' if f=='metal.png' else 'rough-final.png'
     node.image.filepath=str(W/'maps'/n/from_name)
    else:node.image.filepath=str(W/'maps'/n/f)
    node.image.reload()
a=join(hi);a.name='source'
b=join(lo);b.name='deceiver'
a.hide_set(True);a.hide_render=True
select(b)
bpy.ops.wm.save_as_mainfile(filepath=str(W/'assembly.blend'))
bpy.data.objects.remove(a,do_unlink=True)
bpy.ops.wm.save_as_mainfile(filepath=str(W/'master.blend'))

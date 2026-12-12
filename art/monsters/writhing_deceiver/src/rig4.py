import bpy,numpy as np,json,sys
from mathutils import Matrix
from pathlib import Path
out=Path('review/4')
with bpy.data.libraries.load(str(Path('master-r2.blend').resolve()),link=False) as (src,dst):dst.objects=['deceiver']
o=dst.objects[0];bpy.data.collections['LOD0'].objects.link(o)
rig=bpy.data.objects['rig'];rig.animation_data_create()
b=[rig.pose.bones[x['name']] for x in json.load(open(out/'fit.json'))['bones']]
d=np.load(out/'skin.npz')
for vert,pos in zip(o.data.vertices,d['v']):vert.co=pos
o.data.update()
groups={i:o.vertex_groups.new(name=b[i].name) for i in np.unique(d['ix'])}
for i,(js,ws) in enumerate(zip(d['ix'],d['wt'])):
 for j,w in zip(js,ws):
  if w>0:groups[j].add([i],w,'REPLACE')
o.modifiers.new('VI armature','ARMATURE').object=rig
acts=np.load(out/'actions.npz')
for name,H in acts.items():
 act=bpy.data.actions.new(name);act.use_fake_user=True;rig.animation_data.action=act
 prev={}
 for f,frame in enumerate(H):
  transforms={}
  for i,p in enumerate(b):
   parent=transforms.get(p.parent.name,Matrix.Identity(4)) if p.parent else Matrix.Identity(4)
   T=Matrix(frame[i].tolist()) if i in groups and np.any((d['ix']==i)&(d['wt']>0)) else parent
   transforms[p.name]=T
   if T is parent:continue
   M=p.bone.matrix_local;p.matrix_basis=M.inverted()@parent.inverted()@T@M
   if i in prev:p.rotation_quaternion.make_compatible(prev[i])
   prev[i]=p.rotation_quaternion.copy()
   for key in ('location','rotation_quaternion'):p.keyframe_insert(data_path=key,frame=f*.5)
 for fc in act.fcurves:
  for key in fc.keyframe_points:key.interpolation='LINEAR'
 print('baked',name,act.frame_range[:])
rig.animation_data.action=bpy.data.actions['neutral'];bpy.context.scene.frame_set(0)
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(Path('proof.blend' if 'proof' in sys.argv else 'master.blend').resolve()))

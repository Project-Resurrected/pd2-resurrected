import bpy,numpy as np,json
from mathutils import Matrix
from pathlib import Path
rig=bpy.data.objects['rig']
bones=json.load(open('review/4/fit.json'))['bones']
for name,H in np.load('review/5/actions.npz').items():
 act=bpy.data.actions[name];rig.animation_data.action=act
 for h,e in [(68,14),(65,18)]:
  p=rig.pose.bones[bones[h]['name']];M=p.bone.matrix_local
  start=16 if name=='death' else 0
  bpy.context.scene.frame_set(7 if start else 0,subframe=.5 if start else 0)
  prev=p.rotation_quaternion.copy()
  for i in range(start,len(H)):
   frame=H[i]
   p.matrix_basis=M.inverted()@Matrix(frame[e].tolist()).inverted()@Matrix(frame[h].tolist())@M
   p.rotation_quaternion.make_compatible(prev);prev=p.rotation_quaternion.copy()
   for key in ('location','rotation_quaternion'):p.keyframe_insert(data_path=key,frame=i*.5)
  for fc in act.fcurves:
   if p.name in fc.data_path:
    for k in fc.keyframe_points:
     if k.co.x>=start*.5:k.interpolation='LINEAR'
rig.animation_data.action=bpy.data.actions['neutral'];bpy.context.scene.frame_set(0)
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(Path('master.blend').resolve()))

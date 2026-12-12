import bpy,numpy as np
o=bpy.data.objects['head'];me=o.data
uv=me.uv_layers.active.data
a=[]
for p in me.polygons:
 x,y,z=p.center
 if z>.122 and abs(x)>.112 and y>.036:
  a.append([list(uv[i].uv) for i in p.loop_indices])
np.save('horns.npy',a)

import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parent))
from reduce import *
bpy.ops.wm.read_factory_settings(use_empty=True)
high=coll('HIGH');low=coll('LOD0')
o=load('body',high)
a=coords(o);x,y,z=a.T
r=np.array(Matrix.Rotation(math.radians(-40),3,'Z'))
v=a @ r.T
X,Y,Z=v.T
# center the coil and spread the elbows, leaving the head cut in original coordinates
v[:,0]-=.035
v[:,1]-=.032
v[:,2]+=.495
setcoords(o,v*6.35)
bpy.ops.wm.save_as_mainfile(filepath=str(W/'body-raw.blend'))
# Leave shoulder and shoulder ornaments on the thorax.
cut=((y<-.117)&(z>.048)&(x>-.155))|((z>.346)&(x>-.064)&(x<.134)&(y<.028))
cut|=(Z<.467)&(Z>.32)&(((X<-.167)&(Y<-.025))|((X>.155)&(Y<.095)))
bm=bmesh.new();bm.from_mesh(o.data)
bmesh.ops.delete(bm,geom=[p for p in bm.verts if cut[p.index]],context='VERTS')
bm.to_mesh(o.data);bm.free()
inspect(o)
l=o.copy();l.data=o.data.copy();low.objects.link(l);l.name='body'
reduce(l,.012,33000)
bpy.ops.wm.save_as_mainfile(filepath=str(W/'body-cut.blend'))

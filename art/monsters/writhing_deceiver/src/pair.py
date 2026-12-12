import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parent))
from reduce import *
n=sys.argv[-1]
hi=load(n,coll('HIGH'))
if n=='body':
 x,y,z=coords(hi).T
 X=.766*x+.643*y
 cut=((y<-.116)&(z>.04)&(z<.36)&(x>-.152))|((z>.346)&(x>-.084)&(x<.136)&(y<.032)&(y>-.099))
 cut|=(z<.36)&(z>.32)&(x>-.07)&(x<.117)&(y<-.055)
 cut|=(z<-.026)&(z>-.164)&((X<-.137)|(X>.15))
 bm=bmesh.new();bm.from_mesh(hi.data)
 bmesh.ops.delete(bm,geom=[p for p in bm.verts if cut[p.index]],context='VERTS')
 bm.to_mesh(hi.data);bm.free()
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(W/(n+'-pair.blend')))

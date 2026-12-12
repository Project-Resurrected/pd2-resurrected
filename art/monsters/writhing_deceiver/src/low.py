from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).parent))
from reduce import *
bpy.ops.wm.read_factory_settings(use_empty=True)
low=coll('LOD0')
for n in sys.argv[sys.argv.index('--')+1:]:
 a=np.load(str(W/'parts'/(n+'-solid.npz')))
 me=bpy.data.meshes.new(n)
 me.from_pydata(a['v'].tolist(),[],a['f'].tolist());me.update()
 o=bpy.data.objects.new(n,me);low.objects.link(o)
 reduce(o,0,{'body':30000,'head':14000,'grasp':5400,'graspL':5000}[n])
 inspect(o)
 bpy.ops.wm.save_as_mainfile(filepath=str(W/(n+'-low.blend')))
 if n=='body':
  v=coords(o)@np.array(Matrix.Rotation(math.radians(-40),3,'Z')).T
  setcoords(o,(v+[-.035,-.032,.495])*6.35)
  bpy.ops.wm.save_as_mainfile(filepath=str(W/'inspect-body.blend'))

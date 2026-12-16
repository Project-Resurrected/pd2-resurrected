from assetkit.formats import hd_cbvm as vm,hd_particles as hp
from pathlib import Path
import json
d=Path('stage/overlay')
unit=json.loads((d/'hd/character/enemy/rathmabone.json').read_text())
report=json.loads(Path('vfx/flame.json').read_text())
bind={e['name']:e for e in unit['entities'] if e['name'] in report}
assert len(bind)==12
for f in d.rglob('*.particles'):
 pf=hp.ParticleFile(f.read_bytes())
 scripts=[vm.script_text(s) for s in vm.scripts(pf)]
 print(f.name,'render check,kill,fade constant',sum('effect.isRenderingEnabled' in x for x in scripts),sum('self.kill_bool' in x for x in scripts),sum('3.3333' in x for x in scripts))
for k,v in report.items():
 a=bind[k]['components']
 assert any(q.get('targetbone')==v['bone'] for q in a)
 assert any(q.get('hardKillOnDestroy') for q in a)
 assert any(q.get('filename') and (d/q['filename'][5:]).is_file() for q in a)

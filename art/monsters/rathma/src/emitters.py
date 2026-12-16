import json, struct, sys
from assetkit.formats import hd_cbvm
from pathlib import Path
import numpy as np
from assetkit.formats import hd_particles as hp
from assetkit.monster3d import common
from assetkit.view import casc

W = Path(__file__).resolve().parents[1]
GOLEM = 'data/hd/vfx/particles/character/enemy/firegolem/'
GRADIENTS = ['data/hd/vfx/textures/gradient/T_FX_flame_gradient_07.texture',
             'data/hd/vfx/textures/gradient/T_FX_flame_gradient_09.texture',
             'data/hd/vfx/textures/gradient/FX_T_FireGolemGradientTest.texture']
from scipy.spatial.transform import Rotation
from fire_anchors import anchors, load_bind

def recolour(data: bytes, grad: str, drop_untinted: bool) -> tuple[bytes, dict]:
    pf = hp.ParticleFile(data)
    n = sum(pf.replace_string(g, grad) for g in GRADIENTS)
    off = []
    if drop_untinted:
        for i, r in enumerate(pf.renderers()):
            tex = {pf.prop_string(p) for p in r.props.values() if p.string is not None}
            if (len(pf.renderers())==26 and i not in (6,13,19,25)) or r.kind == 'light' or not any(grad == t for t in tex):
                pf.set_enabled(r, False); off.append(i)
    return pf.data(), {'gradients_swapped': n, 'renderers_off': off}


def palm_fire(data):
    """Keep the crest effect's animated tongues, with a palm-sized core."""
    pf = hp.ParticleFile(data)
    edits = []
    for script in hd_cbvm.scripts(pf):
        # The centre billboard adds world-up rise AFTER transforming the source.
        # A wrist-local counter-offset swings beyond the fingers on a raised arm.
        if len(script.consts) <= 19 or not np.allclose(np.frombuffer(script.consts[19], '<f4'), [0, .24] * 4):
            continue
        if script.consts[9] != struct.pack('<f', .30) * 8:
            raise ValueError('unexpected centre flame size')
        script.consts[19] = struct.pack('<2f', 0, .081) * 4
        script.consts[9] = struct.pack('<f', .261) * 8
        if script.consts[12] != struct.pack('<4f', 1, 0, .5, 0) * 2:
            raise ValueError('unexpected centre flame tint')
        script.consts[12] = struct.pack('<4f', 1, 0, 1.18, 0) * 2
        edits.append(script)
    if len(edits) != 8:  # evolve and newborn for each of four centre layers
        raise ValueError('unexpected centre flame layout')
    return hd_cbvm.write_scripts(pf, edits)


def main():
    a = sys.argv[1:]
    out = Path(a[0])
    common.need_monster()
    name = common.NAME
    tex_dir, fx_dir = common.MONSTER['vfx_textures'], common.MONSTER['vfx_particles']
    unit_path = out / common.UNIT_JSON
    unit = json.loads(unit_path.read_text(encoding='utf-8'))
    world = load_bind(W / 'export/bind.npz')
    points = list(anchors(world))
    owned = {'vfx_rathma_' + n for n, *_ in points}
    unit['entities'] = [e for e in unit['entities'] if e['name'] not in owned]
    if any(e.get('id') in range(4200000010, 4200000010 + len(points)) for e in unit['entities']):
        raise ValueError('Rathma fire entity ID already occupied')
    dep = unit['dependencies']
    report = {}
    grad_rel = '%s/%s_flame_gradient.texture' % (tex_dir, name)
    (out / grad_rel).parent.mkdir(parents=True, exist_ok=True)
    (out / grad_rel).write_bytes((W / 'vfx/rathma_flame_gradient.texture').read_bytes())
    grad = 'data/' + grad_rel
    root = casc.from_site()
    def src(n): return root.find(GOLEM + n + '.particles').read_bytes()
    def write(rel, data):
        (out / rel).parent.mkdir(parents=True, exist_ok=True); (out / rel).write_bytes(data); return 'data/' + rel
    parts = []
    golem = 'vfx_fire_golem_back_fire'
    source = src(golem)
    root.close()
    for i, (label, bone, anchor, size) in enumerate(points):
        ent = 'vfx_rathma_' + label
        data, done = recolour(source, grad, True)
        if bone.endswith('_Wrist'):
            data = palm_fire(data)
        rel = write('%s/%s_%s.particles' % (fx_dir, name, ent.replace('vfx_rathma_', 'fire_')), data)
        unit['entities'].append({'type': 'Entity', 'name': ent, 'id': 4200000010 + i, 'components': [
            {'type': 'VfxDefinitionComponent', 'name': ent + '_VfxDefinition', 'filename': rel, 'hardKillOnDestroy': True},
            {'type': 'EntityAttachmentDefinitionComponent', 'name': ent + '_EntityAttachmentDefinition', 'targetbone': bone}]})
        mat = world[bone]
        # Apply source offsets in game axes AFTER moving the rest target.
        pos = anchor.copy()
        if "shoulder" in ent:
            pos += [np.sign(pos[0]) * .11, -.81, 0]
        elif label == 'back':
            pos[1] -= .96
        elif bone == 'chest':
            pos[1] -= 1.04
        local=np.linalg.solve(mat[:3,:3],pos-mat[:3,3])
        rot=Rotation.from_matrix(mat[:3,:3]).inv().as_quat()
        unit['entities'][-1]['components'].append(dict(type='TransformDefinitionComponent',name=ent+'_Transform',position=dict(zip('xyz',local.tolist())),scale=dict.fromkeys('xyz',size),orientation=dict(zip('xyzw',rot.tolist())),inheritOnlyPosition=False))
        done.update(anchor=anchor.tolist(), local_offset=local.tolist(),target=pos.tolist(),scale=size)
        parts.append(rel); report[ent] = dict(done, source=golem, bone=bone)
    dep['particles'] = [d for d in dep.get('particles', []) if d['path'] not in parts] + [{'path': p} for p in dict.fromkeys(parts)]
    dep['textures'] = [t for t in dep['textures'] if t['path'] != grad] + [{'path': grad}]
    unit_path.write_text(json.dumps(unit, separators=(',', ':')), encoding='utf-8')
    rp = Path(a[a.index('--report') + 1]) if '--report' in a else W / 'vfx/flame.json'
    rp.write_text(json.dumps(report, indent=1), encoding='utf-8')
    print(json.dumps(report, indent=1))


if __name__ == '__main__':
    main()

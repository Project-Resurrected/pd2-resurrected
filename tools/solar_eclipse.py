"""Build the Solar Eclipse portal with the pinned AssetKit. Run from the repository root."""
import base64
import json
from pathlib import Path
import re
import struct
import sys

import pd2_table

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(pd2_table.toolkit(ROOT)))

import numpy as np
from assetkit.formats import d2r_texture as texture
from assetkit.fx import api, graph, lang
from assetkit.fx.pfile import PFile

DATA = ROOT / "files/data"
PORTALS = DATA / "hd/vfx/particles/objects/vfx_only/town_portal"
SOURCE = PORTALS / "vfx_invader_portal_black.particles"
OUTPUT = PORTALS / "solar_eclipse.particles"
MASK = "data/hd/vfx/textures/solar_eclipse/"
# Center-to-center rim height at 1080p in the same Blood Moor view.
PORTAL_SCALE = 182 / 140
RIM_RADIUS = 5.65 * .61
GROUND_DROP = 3.65
RIPPLE_MIN = .5
RIPPLE_GROWTH = 4.24


def masks():
    """Polar filaments, wind-sheared loops, diffraction spikes and two star populations."""
    n = 512
    y, x = (np.indices((n, n), dtype=float) + .5) * (2 / n) - 1
    y = -y
    radius = .61
    r, a = np.hypot(x, y) / radius, np.arctan2(y, x)
    rng = np.random.default_rng(3330)

    def bell(d, width):
        return np.exp(-(d / width) ** 2)

    def turbulence(theta, freq, octaves):
        return sum(np.sin(theta * (freq * 2**j + j) + rng.random() * 6.28) * .68**j
                   for j in range(octaves))

    yield "shadow", np.clip((1.007 - r) * 150, 0, 1)
    inner = np.hypot(x, y + .128) / radius
    yield "vault", np.clip((.80 - inner) * 11, 0, 1)
    for i in range(2):
        stars = np.zeros_like(r)
        for _ in range(72):
            sx, sy = rng.uniform(-.47, .47, 2)
            if np.hypot(sx, sy) > .445:
                continue
            u, v = x - sx, y - sy
            size = rng.uniform(.0015, .0046)
            light = bell(np.hypot(u, v), size)
            if size > .00435:
                light += .24 * (bell(u, .002) * bell(v, .022) + bell(v, .002) * bell(u, .022))
            stars += light * rng.uniform(.23, .89)
        yield f"stars{i}", stars

    # The lip is offset below the occluding disc, leaving a dark crescent overhead.
    swirl = a + 2.8 * r + .09 * turbulence(a + r, 3, 5)
    cloud = turbulence(swirl, 6, 6) + .35 * turbulence(a - r * 3, 9, 5)
    yield "nebula", bell(r - .747 - .038 * cloud, .115) * (.52 + .21 * cloud)
    yield "veil", bell(r - .745 - .032 * cloud, .034) * (.53 + .25 * turbulence(swirl, 8, 6))
    wind = turbulence(a + .2 * r, 17, 7)
    edge = r - 1 + .002 * wind
    yield "limb", bell(edge, .008) + .29 * bell(edge, .022) + .041 * bell(edge, .062)
    yield "crown", bell(edge, .026) * (.46 + .41*np.sin(a)) + bell(edge, .146) * (.075 + .063*np.sin(a))
    yield "corona", np.where(edge > 0, np.exp(-np.maximum(edge, 0) / (.041 + .015 * abs(wind)))
                              * (.38 + .23 * wind), 0)
    # Independently timed loops, each with two anchored feet and a turbulent crest.
    for i, (theta, scale, shear) in enumerate([(1.07, .415, .47), (2.49, .232, -.18), (.21, .29, .82)]):
        loop = np.zeros_like(r)
        for strand in range(3):
            u = (x * np.cos(theta) + y * np.sin(theta)) / radius - 1
            v = (y * np.cos(theta) - x * np.sin(theta)) / radius
            u, v = u / scale, v / scale
            v = v + shear * u - .22 * u**2 + .079 * strand
            angle = np.arctan2(v, u - .32)
            dist = np.hypot(u - .32, v * 1.22)
            w = turbulence(angle + dist * .9, 4 + i, 5)
            d = dist - .62 - .022 * w - .043 * strand
            loop += (bell(d, .012) + .17 * bell(d, .067)) * np.clip(.52 + .38*w, 0, 1)
        yield f"plasma{i}", loop * np.clip((r - .985) * 30, 0, 1)
    sparkle = bell(r, .059) + .255 * bell(r, .169)
    for angle, extent in [(0, .95), (1.57, .68), (.78, .49), (-.78, .44)]:
        u, v = x*np.cos(angle) + y*np.sin(angle), y*np.cos(angle) - x*np.sin(angle)
        sparkle += bell(v, .005) * np.exp(-abs(u) * 7 / extent) * np.clip((1-abs(u))*8, 0, 1)
    yield "diamond", sparkle
    rr = np.hypot(x, y * 4.6)
    wave = rr + .006 * turbulence(np.arctan2(y*4.6, x), 14, 5)
    # The two rings grow through the same range. For each texel find the point on
    # its path (s*x, s*y - drop) nearest the aperture. Fade out the part of the
    # rear arc that could cross it, including a margin for mip filtering. The
    # foreground half stays intact. Ignition and close scale both paths together.
    nearest = np.clip(GROUND_DROP * y / (x*x + y*y), RIPPLE_MIN, RIPPLE_MIN + RIPPLE_GROWTH)
    clearance = np.hypot(nearest*x, nearest*y - GROUND_DROP) - RIM_RADIUS
    visible = np.clip((clearance - .055) / .09, 0, 1)
    yield "ripple", visible * (bell(wave - .72, .012) + .5 * bell(wave - .67, .019)
                               + .24 * bell(rr - .72, .083)) * (.75 + .25 * np.sin(x * 77 + rr * 14))


def write_masks():
    cache = DATA / "hd/texture_desc_cache.json"
    original = cache.read_bytes()
    rows = []
    for name, mask in masks():
        name = MASK + name + ".texture"
        path = ROOT / "files" / name
        pixels = np.uint8(np.sqrt(np.clip(mask, 0, 1)) * 255 + .5)
        mips = [texture.bc4_encode(m).ljust(8, b"\0") for m in texture.mip_chain(pixels, 10)]
        texture.write_texture(path, texture.FMT_BC4, 512, 512, mips)
        tail = mips[-5:]
        thumb = struct.pack("<II", len(tail), 4)
        for i, mip in enumerate(tail):
            thumb += struct.pack("<II", len(mip), 36 - 8*i + sum(map(len, tail[:i])))
        rows.append(dict(filename=name, treatAsDecal=False, type=2, width=512, height=512, depth=1,
                         levels=10, format=63, layoutType=0, layoutData=0, thumbnailMip=5,
                         thumbnailBase64=base64.b64encode(thumb + b"".join(tail)).decode()))
    # Preserve every other descriptor byte for byte.
    keep = re.sub(rb',\{"filename":"' + re.escape(MASK.encode()) + rb'[^{}]+\}', b'', original)
    updated = keep[:-1] + b"," + json.dumps(rows, separators=(",", ":")).encode()[1:]
    assert [r for r in json.loads(updated) if not r["filename"].startswith(MASK)] == [
        r for r in json.loads(original) if not r["filename"].startswith(MASK)]
    cache.write_bytes(updated)


def layers():
    # mask, RGB radiance, half extent, rotation, gain, screen-space X/Y
    yield "shadow", (.015, .009, .014), "5.65", "0.0", "1.0", "0.0", "0.0"
    yield "vault", (.022, .024, .076), "5.65", "0.0", "1.0", "0.0", "0.0"
    for i in range(2):
        yield (f"stars{i}", (.72, .76, 1.28), "5.65", ("0.049*t", "-0.076*t")[i],
               ("0.93+0.34*sin(t*2.84)", "0.7+0.42*cos(t*1.71)")[i], "0.0", "-0.73")
    yield "nebula", (.23, .21, .49), "5.65+0.11*sin(t*1.3)", "0.14*t", "0.93", "0.0", "-0.73"
    yield "veil", (.39, .34, .63), "5.69+0.13*cos(t*1.78)", "-0.21*t", "0.66", "0.0", "-0.73"
    yield "veil", (1.11, .72, .32), "6.11", "0.19*t", "0.39", "0.0", "-0.73"
    yield "corona", (1.65, .82, .32), "5.65", "0.23*t", "0.85+0.19*sin(t*3.4)", "0.0", "0.0"
    yield "corona", (1.2, .88, .51), "5.68", "-0.37*t", "0.72+0.17*cos(t*4.6)", "0.0", "0.0"
    yield "limb", (3.0, 2.42, 1.85), "5.65", "0.09*t", "1.0+0.13*sin(t*3.24)", "0.0", "0.0"
    yield "crown", (1.92, 1.7, 1.44), "5.65", "0.0", "1.0+0.24*sin(2.7*t)", "0.0", "0.0"
    for i, speed in enumerate((.352, .463, .57)):
        for shift in (0., .5):
            phase = f"frac(t*{speed}+{i/3+shift:.6f})"
            yield (f"plasma{i}", (2.44, 1.49, .57), f"5.16+0.98*{phase}",
                   f"0.08*sin(t*{speed*3})+0.24*{phase}", f"sin(3.14159*{phase})*0.86", "0.0", "0.0")
    for i in range(2):
        phase = f"frac(t*0.72+{i*.5})"
        yield ("ripple", (1.7, 1.06, .41), f"{RIPPLE_MIN}+{RIPPLE_GROWTH}*{phase}", "0.0",
               f"sin(3.14159*{phase})*0.87", "0.0", f"-{GROUND_DROP}")
    # The game's view.axisSide points right. AssetKit's offline camera mirrors this axis.
    yield ("diamond", (5.2, 4.1, 2.14), "2.68+0.19*sin(3.2*t)", "0.13*sin(1.31*t)",
           "(1.0+0.27*cos(t*4.13))*(1.0+1.5*close)", "3.4465*cos(angle)", "3.4465*sin(angle)")


def evolve(kind, spec):
    _, (red, green, blue), size, rotation, gain, x, y = spec
    if spec[0] in ("vault", "veil", "nebula", "stars0", "stars1"):
        gain = f"({gain})*saturate((opening-0.48)*2.3)*(1.0-close)"
    return f"""#kind {kind}
extern int ObjectState = "__a_ObjectState" [3 2 1];
extern ctx ParticleContextI = "ParticleContextI" [3 2 1];
extern ctx ParticleContextS = "ParticleContextS" [4 2 1];
extern ctx SceneContext = "SceneContext" [2 2 1];
extern float effect.dt = "effect.dt" [4 2 1];
extern float3 self._4 = "4" [4 0 1];
extern float self._5 = "5" [4 0 3];
extern float3 self._9 = "9" [4 0 6];
extern float self._A = "A" [4 0 6];
extern float self._B = "B" [4 0 6];
extern float4 self._C = "C" [4 0 6];
extern float self._D = "D" [4 0 6];
extern bool self._E = "E" [4 0 6];
extern none;
extern int EffectID = "EffectID" [4 2 1];

float t = effect.age();
float close = min(1.0, self._5 + ((ObjectState >= 3 || !effect.isRunning()) ? effect.dt * 2.42 : 0.0));
self._5 = close;
float rise = ObjectState == 2 ? 1.0 : saturate(t * 1.78);
float opening = rise*rise*(3.0-2.0*rise);
float scale = {PORTAL_SCALE}*(0.055+0.945*opening)*(1.0-close*close);
float angle = 3.61 - (1.0-opening)*4.88 + 0.04*sin(1.54*t) + close*2.5;
float3 offset = view.axisSide(0)*({x}) + view.axisUp(0)*({y});
self._9 = xform_l2w_f_masked(self._4, 17) + offset*scale;
self._A = ({size})*{"(scale+0.18*close+0.28*(1.0-opening))" if spec[0] == "diamond" else "scale"};
self._B = {rotation};
self._C = float4({red}, {green}, {blue}, 1.0);
self._D = ({gain})*(1.0-saturate((close-0.86)*7.15));
self._E = effect.isRenderingEnabled();
self.kill(close >= 1.0);
"""


def particles():
    # Retain the mod's ObjectState entry, state gate and light. Build an independent set
    # of immortal billboard streams on their sustain event, including post-join state 2.
    original = SOURCE.read_bytes()
    donor = PFile.read(original)
    pf = PFile.read(original)
    source = graph.load(original)
    template = source.layer("Starburst")
    # D2R resolves __a_ObjectState through the layer's CLayerCompileCacheAttrib
    # before evaluating its scripts. The Starburst template has no state input.
    state, = donor.obj(source.layer("light").obj).arr(3)
    assert donor.str_field(donor.obj(state), 0) == "__a_ObjectState"
    specs = list(layers())
    cards = []
    for i, spec in enumerate(specs):
        copied = pf.copy_from(donor, [template.obj, state])
        layer = copied[template.obj]
        node = pf.obj(layer)
        node.set_arr(3, [copied[state]])
        pf.set_str(node, 20, f"Eclipse {i} {spec[0]}")
        node.set(0, bytes(32) + node.get(0)[32:], 4)  # invLife = 0 until the closing transition
        cards.append(pf.add(pf.new("CLayerGraphCompileCache_LayerSlot", layer=layer, inputs=[2])))
    for g in graph._graphs(pf, None):
        root = pf.obj(g)
        slots, events = root.arr(3), root.arr(4)
        pf.obj(slots[2]).set_arr(2, [2])
        pf.obj(slots[5]).set_arr(1, [2])
        pf.obj(events[1]).set_arr(2, [1])
        pf.obj(events[3]).set_u32(1, 1)
        pf.obj(events[3]).set_arr(2, list(range(2, 3 + len(cards))))
        root.set_arr(3, [slots[0], slots[2], slots[5], *cards])
        root.set_arr(4, [events[0], events[1], events[3]])
        light = pf.obj(pf.obj(slots[5]).u32(0))
        light.set(0, light.get(0)[:32] + struct.pack("<4f", 1, .52, .17, 1)*2, 4)
    pf.remove(pf.unreachable())
    effect = graph.load(pf.data())
    for i, layer in enumerate(effect.layers[3:]):
        props = layer.renderers[0].props
        pf.set_str(pf.obj(props["Blend.TextureBase"]["obj"]), 3, MASK + specs[i][0] + ".texture")
        # Draw the ripples behind the opaque limb, even at coarse mip levels.
        order = {"ripple": -1.0, "shadow": -.6, "vault": -.3}
        for key, value in [("Transparent.Type", 2 if i < 2 else 0), ("SoftParticles", False),
                           ("Transparent.CameraSortOffset", order.get(specs[i][0], 0.0))]:
            prop = props[key]
            pf.obj(prop["obj"]).set(2, graph.prop_bytes(prop["type_id"], value))
    # The source's removed mesh layers leave stale file names in the PopcornFX string table.
    used = {v["string"] for r in graph.load(pf.data()).renderers for v in r.props.values() if v["string"]}
    for index, value in enumerate(pf.strings):
        if value.lower().endswith((".texture", ".model")) and value not in used:
            pf.strings[index] = ""
    file = api.parse_file(pf.data())
    scripts = {s.obj + 1: s for s in api.cb.scripts(file)}
    replacements = []
    for layer, spec in zip(effect.layers[3:], specs, strict=True):
        for ref in layer.evolve_scripts:
            old = scripts[ref]
            script = lang.compile(evolve(old.kind, spec))
            script.obj = old.obj
            replacements.append(script)
    return api.cb.write_scripts(file, replacements)


def bind():
    logical = "hd/objects/vfx_only/town_portal.json"
    definition = json.loads(api.make_fs(["casc"]).read(logical))
    root = next(e for e in definition["entities"] if e["name"] == "entity_root")
    variants = next(c["vfx"] for c in root["components"] if c["type"] == "VfxVariantComponent")
    assert len(variants) == 2
    path = OUTPUT.relative_to(ROOT / "files").as_posix()
    variants.append(dict(variants[0], name="entity_root_VfxVariant_vfx_2", filename=path))
    dependencies = definition["dependencies"]
    dependencies["particles"].append({"path": path})
    textures = {p["string"] for r in graph.load(OUTPUT).renderers for p in r.props.values()
                if p["type"] == "texture" and p["string"]}
    existing = {d["path"] for d in dependencies["textures"]}
    dependencies["textures"].extend({"path": name} for name in sorted(textures - existing))
    (DATA / logical).write_text(json.dumps(definition, separators=(",", ":")) + "\n", encoding="utf-8", newline="\n")


if __name__ == "__main__":
    data = particles()
    write_masks()
    OUTPUT.write_bytes(data)
    bind()

"""Build the Solar Eclipse portal with the pinned AssetKit. Run from the repository root."""
import argparse
import base64
import hashlib
import json
from pathlib import Path
import re
import struct
import sys

import numpy as np
import pd2_table

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(pd2_table.toolkit(ROOT)))

from assetkit.formats import d2r_texture as texture  # noqa: E402
from assetkit.fx import api, graph, lang  # noqa: E402
from assetkit.fx.pfile import PFile  # noqa: E402

DATA = ROOT / "files/data"
PORTALS = DATA / "hd/vfx/particles/objects/vfx_only/town_portal"
SOURCE = PORTALS / "vfx_invader_portal_black.particles"
# D2Prism retains this exact path before first use. See the portal VFX research.
RETAINED = PORTALS / "vfx_town_portal.particles"
# Retired variant 2 keeps its artwork and index. The active Wake gets the retained path.
OUTPUT = PORTALS / "vfx_solar_eclipse.particles"
DEFINITION = DATA / "hd/objects/vfx_only/town_portal.json"
STOCK_DEFINITION = "1d169b59fa2d5e7f70c34ce0a6874b19e18cf4609d0bbc80740af3d0c78fd8fe"
STOCK_EFFECTS = {
    "93847": "d739fab1236a5c820d20df7e24b1ec8db361c9d226db07ed78daa82e5629e545",
    "95032": "a61afd432b9c75d7971e001925cc1b30a948490e7b5729fe5db621978c428737",
}
MASK = "data/hd/vfx/textures/solar_eclipse/"
# Center-to-center rim height at 1080p in the same Blood Moor view.
PORTAL_SCALE = 182 / 140
RIM_RADIUS = 5.65 * .61
GROUND_DROP = 3.65
RIPPLE_MIN = .5
RIPPLE_GROWTH = 4.24
# Roots in screen space. Each pair unwinds in a different direction and tempo.
ARCS = ((.90, .455, .54, .24), (2.86, .235, -.44, -.31), (.02, .25, .48, .48))


def soften(image, radius):
    """Small separable Gaussian for radiance around a filament."""
    weights = np.exp(-.5 * (np.arange(-radius, radius+1) / (.44*radius))**2)
    for axis in (0, 1):
        image = sum(w * np.roll(image, j-radius, axis)
                    for j, w in enumerate(weights / weights.sum()))
    return image


def prominence(n, rng, angle, reach, sweep, twist):
    """Trace an erupting magnetic arc and its split, progressively finer trails."""
    glow = np.zeros((n, n))
    dust = np.zeros_like(glow)
    t = np.linspace(0, 1, 900)
    for strand in range(26):
        # A bundle leaves the surface together and fans out around a curled tip.
        fan = rng.normal() * (.025 if strand < 6 else .10)
        wave = rng.uniform(0, 6.28)
        turn = (1.13 + fan) * np.pi * t
        height = reach * ((.45 + fan) * (1 - np.cos(turn * 1.68)) + .12*np.sin(turn))
        drift = sweep * (.66*t - .37*np.sin(turn*1.67) + fan*np.sin(turn))
        flutter = sum(np.sin(t*k + wave*k) / k for k in (14, 31, 58, 133))
        theta = angle + drift + twist*height + .14*flutter
        r = .61 * (1 + height + .16*flutter)
        # Center each sprite on its foot, so a flare can unfurl, curl and drift
        # away from the surface independently of the surrounding corona.
        x = (1 + (r*np.cos(theta) - .61*np.cos(angle))*1.72) * (n/2)
        y = (1 - (r*np.sin(theta) - .61*np.sin(angle))*1.72) * (n/2)
        weight = (.88 + .12*np.cos(21*t + wave)) * np.exp(-1.85*t)
        weight *= np.clip(1.2 - 1.4*t + .35*np.sin(t*19 + wave), 0, 1)
        weight *= 1 if strand < 3 else .16
        # Subpixel line coverage keeps the slender ends continuous at game scale.
        for dx, dy in ((0, 0), (0, 1), (1, 0), (1, 1)):
            xx, yy = x.astype(int)+dx, y.astype(int)+dy
            valid = (xx >= 0) & (xx < n) & (yy >= 0) & (yy < n)
            energy = (1-abs(xx-x)) * (1-abs(yy-y)) * weight
            np.add.at(glow, (yy[valid], xx[valid]), energy[valid])
        idx = rng.integers(0, len(t), 7)
        xx = (x[idx] + rng.normal(0, 8, len(idx))).astype(int)
        yy = (y[idx] + rng.normal(0, 8, len(idx))).astype(int)
        valid = (xx >= 0) & (xx < n) & (yy >= 0) & (yy < n)
        dust[yy[valid], xx[valid]] = rng.uniform(.15, 1., valid.sum())
    return (.42*glow + .32*soften(glow, 4) + .21*soften(glow, 15) +
            .09*soften(glow, 32) + .85*dust + .68*soften(dust, 2))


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
    for i, arc in enumerate(ARCS):
        flare = prominence(n, rng, *arc)
        yield f"plasma{i}", flare * np.clip((1-np.maximum(abs(x), abs(y)))*13, 0, 1)
    sparkle = bell(r, .056) + .24 * bell(r, .164) + .022 * bell(r, .42)
    for angle, extent in [(0, 1.), (1.57, .77), (.78, .61), (-.78, .5), (.29, .32), (1.15, .33)]:
        u, v = x*np.cos(angle) + y*np.sin(angle), y*np.cos(angle) - x*np.sin(angle)
        sparkle += bell(v, .0035+.008*np.exp(-abs(u)*12)) * np.exp(-abs(u) * 7 / extent) * np.clip((1-abs(u))*8, 0, 1)
    yield "diamond", sparkle
    rr = np.hypot(x, y * 4.25)
    az = np.arctan2(y*4.25, x)
    # The two rings grow through the same range. For each texel find the point on
    # its path (s*x, s*y - drop) nearest the aperture. Fade out the part of the
    # rear arc that could cross it, including a margin for mip filtering. The
    # foreground half stays intact. Ignition and close scale both paths together.
    nearest = np.clip(GROUND_DROP * y / (x*x + y*y), RIPPLE_MIN, RIPPLE_MIN + RIPPLE_GROWTH)
    clearance = np.hypot(nearest*x, nearest*y - GROUND_DROP) - RIM_RADIUS
    visible = np.clip((clearance - .055) / .09, 0, 1)
    for i in range(2):
        # Broken caustics with a fine rim and staggered spiral wakes.
        current = turbulence(az+rr*.42, 8+i, 5)
        wave = rr + .0065*current
        glints = np.maximum(0, turbulence(az-rr*.8, 19+i, 4))**2
        foam = bell(wave-.76, .010)*(.14 + .24*glints) + bell(rr-.75, .061)*.065
        for j in range(6):
            turn = az + j*2.4 + rr*(4.2 if i else -4.7)
            crest = wave - (.29 + j*.097) - .075*np.sin(turn)
            foam += bell(crest, .008+j*.0009) * np.maximum(0, np.cos(turn))**3 * (.29+.12*glints)
        foam += bell(rr-.65, .18) * (rng.random(r.shape) > .988) * glints
        yield ("ripple", "wake")[i], visible * foam
    # A small pool of reflected light beneath the opening and sparks near the ground.
    pool = .21*bell(rr, .15) + .014*bell(rr, .43)
    pool += (bell(rr-.19, .013) + .55*bell(rr-.32, .009))*(.42+.14*current)
    pool += .95*bell(x, .009)*bell(y, .093) + .36*bell(y, .006)*bell(x, .29)
    pool += bell(rr-.43, .24)*(rng.random(r.shape) > .992)*.55
    yield "pool", pool*visible*np.clip((.92-rr)*5, 0, 1)


def write_masks(data_dir, prefix=MASK, source=masks):
    cache = data_dir / "hd/texture_desc_cache.json"
    original = cache.read_bytes()
    rows = []
    for name, mask in source():
        name = prefix + name + ".texture"
        path = data_dir / name.removeprefix("data/")
        path.parent.mkdir(parents=True, exist_ok=True)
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
    # Preserve every other descriptor byte for byte. Rows already there keep their place; new ones go last.
    pattern = rb',\{"filename":"' + re.escape(prefix.encode()) + rb'[^{}]+\}'
    first = re.search(pattern, original)
    keep = re.sub(pattern, b'', original)
    at = first.start() if first else len(keep) - 1
    updated = keep[:at] + b"," + json.dumps(rows, separators=(",", ":")).encode()[1:-1] + keep[at:]
    assert [r for r in json.loads(updated) if not r["filename"].startswith(prefix)] == [
        r for r in json.loads(original) if not r["filename"].startswith(prefix)]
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
    for i, speed in enumerate((.293, .437, .363)):
        for j in range(2):
            yield (f"plasma{i}", (3.75, 2.52, 1.31) if not j else (2.68, 1.55, .55),
                   "extent", "curl", "pulse", "lift*cos(root)", "lift*sin(root)", i, j, speed)
        # Independently moving embers peel away from each foot.
        yield ("diamond", (3.9, 2.61, 1.24), "0.29+0.24*pulse", "t*1.2", "pulse",
               "spark*cos(trail)", "spark*sin(trail)", i, 2, speed)
    for name, speed, shift in (("ripple", .41, 0.), ("wake", .41, .5), ("wake", .57, .22)):
        phase = f"frac(t*{speed}+{shift})"
        yield (name, (1.55, .96, .43), f"{RIPPLE_MIN}+{RIPPLE_GROWTH}*{phase}", "0.0",
               f"sin(3.14159*{phase})*0.84", "0.0", f"-{GROUND_DROP}")
    yield "pool", (2.25, 1.68, .89), "3.48+0.15*sin(t*3.72)", "0.0", "1.0+0.23*cos(4.1*t)", "0.0", "-3.92"
    # The game's view.axisSide points right. AssetKit's offline camera mirrors this axis.
    yield ("diamond", (5.2, 4.1, 2.14), "2.68+0.19*sin(3.2*t)", "0.13*sin(1.31*t)",
           "(1.0+0.27*cos(t*4.13))*(1.0+1.5*close)", "3.4465*cos(angle)", "3.4465*sin(angle)")


# The Starburst template's stream bindings, shared with the other billboard portals (archangels_wake.py).
EXTERNS = """extern int ObjectState = "__a_ObjectState" [3 2 1];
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
"""


def evolve(kind, spec):
    _, (red, green, blue), size, rotation, gain, x, y, *motion = spec
    flow = ""
    if motion:
        i, j, speed = motion
        direction = -1.0 if i == 1 else 1.0
        # Drive the two filaments with different clocks. Noise varies the reach
        # and time of each burst without a discontinuity at the phase wrap.
        flow = f"""
float clock = t*{speed*(1., 1.29, 1.77)[j]:.6f}+{i*.31+j*.47:.6f};
float phase = frac(clock+0.067*sin(t*1.15+{i*1.6})+0.046*sin(clock*3.3));
float wave = sin(phase*3.14159265);
float wind = noise(t*0.39+{i*5.3+j*1.72});
float swell = 0.52+0.48*sin(clock*2.67+{i*1.4+j*.8});
float root = {ARCS[i][0]}+0.25*sin(t*0.77+{i*2.1})+0.16*wind+{direction}*(phase-0.43)*0.42;
float extent = (0.45+3.04*sqrt(phase))*(0.67+0.57*swell+0.12*wind);
float curl = {direction}*(phase*1.47-0.78)+0.19*sin(t*2.63+{i*1.7})+0.16*wind;
float pulse = wave*wave*(0.82+0.61*swell+0.16*sin(phase*16.0));
float lift = {RIM_RADIUS}+0.79*phase*phase*phase;
float spark = {RIM_RADIUS}+phase*(1.33+0.6*swell)+0.28*wave;
float trail = root+{direction}*(0.52*phase-0.15*sin(phase*5.9));
"""
    if spec[0] in ("ripple", "wake", "pool"):
        # Fade the ground reflection before the final glint contracts to a few pixels.
        gain = f"({gain})*saturate((0.89-close)*5.0)*saturate(opening*3.0)"
    if spec[0] in ("vault", "veil", "nebula", "stars0", "stars1"):
        gain = f"({gain})*saturate((opening-0.48)*2.3)*(1.0-close)"
    return f"""#kind {kind}
{EXTERNS}
float t = effect.age();
float close = min(1.0, self._5 + ((ObjectState >= 3 || !effect.isRunning()) ? effect.dt * 2.42 : 0.0));
self._5 = close;
float rise = ObjectState == 2 ? 1.0 : saturate(t * 1.78);
float opening = rise*rise*(3.0-2.0*rise);
float scale = {PORTAL_SCALE}*(0.055+0.945*opening)*(1.0-close*close);
float angle = 3.61 - (1.0-opening)*4.88 + 0.04*sin(1.54*t) + close*2.5;
{flow}
float3 offset = view.axisSide(0)*({x}) + view.axisUp(0)*({y});
self._9 = xform_l2w_f_masked(self._4, 17) + offset*scale;
self._A = ({size})*{"(scale+0.18*close+0.28*(1.0-opening))" if spec[0] == "diamond" else "scale"};
self._B = {rotation};
self._C = float4({red}, {green}, {blue}, 1.0);
self._D = ({gain})*(1.0-saturate((close-0.86)*7.15));
self._E = effect.isRenderingEnabled();
self.kill(close >= 1.0);
"""


def eclipse_depth(name):
    # Draw the ripples behind the opaque limb, even at coarse mip levels.
    order = {"ripple": -1.0, "wake": -1.0, "pool": -1.0, "shadow": -.6, "vault": -.3}
    return -1.2 if name.startswith("plasma") else order.get(name, 0.0)


def particles(specs=None, evolver=evolve, prefix=MASK, label="Eclipse", blended=("shadow", "vault"),
              depth=eclipse_depth, glow=(1, .52, .17)):
    """The billboard portal: one card per spec (mask name first), `blended` masks alpha blended, the rest additive."""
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
    specs = list(specs or layers())
    cards = []
    for i, spec in enumerate(specs):
        copied = pf.copy_from(donor, [template.obj, state])
        layer = copied[template.obj]
        node = pf.obj(layer)
        node.set_arr(3, [copied[state]])
        pf.set_str(node, 20, f"{label} {i} {spec[0]}")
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
        light.set(0, light.get(0)[:32] + struct.pack("<4f", *glow, 1)*2, 4)
    pf.remove(pf.unreachable())
    effect = graph.load(pf.data())
    for i, layer in enumerate(effect.layers[3:]):
        props = layer.renderers[0].props
        name = specs[i][0]
        pf.set_str(pf.obj(props["Blend.TextureBase"]["obj"]), 3, prefix + name + ".texture")
        for key, value in [("Transparent.Type", 2 if name in blended else 0), ("SoftParticles", False),
                           ("Transparent.CameraSortOffset", depth(name))]:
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
            script = lang.compile(evolver(old.kind, spec))
            script.obj = old.obj
            replacements.append(script)
    return api.cb.write_scripts(file, replacements)


def qualify(build, effect, definition):
    if build not in STOCK_EFFECTS:
        raise ValueError(f"Unaudited game build {build}. Recheck the retained portal paths.")
    if hashlib.sha256(effect).hexdigest() != STOCK_EFFECTS[build]:
        raise ValueError(f"Stock portal effect changed on {build}. Repeat the consumer audit.")
    if hashlib.sha256(definition).hexdigest() != STOCK_DEFINITION:
        raise ValueError("Stock town portal definition changed. Recheck the root and variants.")


def check_consumer(name, data):
    # Match the basename even in embedded subeffects, relative paths and JSON
    # with different slash escaping. The stock red and blue names have suffixes.
    lower = data.lower()
    if RETAINED.name.encode() in lower or RETAINED.name.encode("utf-16le") in lower:
        raise ValueError(f"Unexpected consumer of the retained portal effect in {name}")


def stock_definition(game):
    from assetkit.view.casc import build_of_folder
    from modkit.casc import Storage

    build = build_of_folder(game)
    storage = Storage(game)
    try:
        definition = storage.read("data:" + DEFINITION.relative_to(ROOT / "files").as_posix())
        effect = storage.read("data:" + RETAINED.relative_to(ROOT / "files").as_posix())
        qualify(build, effect, definition)
        # Use this installation's own index. A cached list from another build
        # cannot detect a new consumer of the unsuffixed filename.
        counts = {".json": 0, ".particles": 0}
        for name, size, available in storage.files():
            suffix = Path(name).suffix.lower()
            if suffix in counts:
                if not available:
                    raise ValueError(f"Missing local stock asset {name}")
                data = storage.read(name)
                if not data or len(data) != size:
                    raise ValueError(f"Incomplete stock asset {name}")
                check_consumer(name, data)
                counts[suffix] += 1
        if counts != {".json": 8159, ".particles": 2206}:
            raise ValueError(f"Stock asset inventory changed on {build}: {counts}")
        return definition
    finally:
        storage.close()


def bind(stock, effect):
    definition = json.loads(stock)
    root = next(e for e in definition["entities"] if e["name"] == "entity_root")
    variants = next(c["vfx"] for c in root["components"] if c["type"] == "VfxVariantComponent")
    assert len(variants) == 2
    path = OUTPUT.relative_to(ROOT / "files").as_posix()
    variants.append(dict(variants[0], name="entity_root_VfxVariant_vfx_2", filename=path))
    dependencies = definition["dependencies"]
    dependencies["particles"].append({"path": path})
    invader = "data/hd/vfx/particles/objects/vfx_only/town_portal/vfx_invader_portal_black.particles"
    variants.append(dict(variants[0], name="entity_root_VfxVariant_vfx_3", filename=invader))
    dependencies["particles"].append({"path": invader})
    textures = {p["string"] for r in graph.load(effect).renderers for p in r.props.values()
                if p["type"] == "texture" and p["string"]}
    existing = {d["path"] for d in dependencies["textures"]}
    dependencies["textures"].extend({"path": name} for name in sorted(textures - existing))
    return (json.dumps(definition, separators=(",", ":")) + "\n").encode()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game", required=True, type=Path, help="Stock D2R installation to audit (read only)")
    parser.add_argument("--verify", action="store_true", help="Check stock and committed bindings without writing")
    args = parser.parse_args()
    stock = stock_definition(args.game)
    data = particles()
    # Rebuilding the retired look must preserve the active fifth stream.
    import archangels_wake as wake
    bound = wake.bind(bind(stock, data), RETAINED.read_bytes())
    if args.verify:
        if OUTPUT.read_bytes() != data or DEFINITION.read_bytes() != bound:
            raise SystemExit("Regenerate the Angelic Portal effect and bindings")
    else:
        write_masks(DATA)
        OUTPUT.write_bytes(data)
        DEFINITION.write_bytes(bound)

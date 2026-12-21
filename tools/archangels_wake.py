"""Build the Archangel's Wake portal (#3541) with the pinned AssetKit. Run from the repository root.

Two broad silk sweeps per side, gossamer white-gold filaments, rise from the roots of a pointed arch whose deep
blue-violet doorway holds a starry nebula and a spiral at its floor. Broken, tilted gold rings cross in front;
light pools on the ground. Every shape is a bundle of curved strands drawn into BC4 masks, shown on camera-facing
cards by the Angelic Portal's billboard builder (solar_eclipse.py). Highlight phases, breath, sway, drifting rings and
rising motes animate on one 12 s loop. Variant 4 is appended to both portal definitions."""
import argparse
import json
import math

import numpy as np

import solar_eclipse as eclipse

ROOT = eclipse.ROOT
DATA = eclipse.DATA
OUTPUT = eclipse.PORTALS / "vfx_archangels_wake.particles"
DEFINITIONS = (eclipse.DEFINITION, eclipse.DEFINITION.with_name("portal_permanent.json"))
MASK = "data/hd/vfx/textures/archangels_wake/"
VARIANT = 4
N = 512
LOOP = 12.0  # every motion's period divides it, so the idle portal loops cleanly
# The art is laid out on a 1254-unit square design frame (x right, y down): centre line x 624, ground y 845, the
# doorway x 460-783 under a pointed head at y 280, its crown cusp at y 165. S world units per frame unit.
S, CX, GROUND, SILL = .0145, 624.0, 845.0, -3.55
# Cards: (centre y, half extent) in frame units. The scene card holds the wings, the inner one the doorway.
SCENE, INNER, VORTEX = (520.0, 650.0), (555.0, 330.0), (770.0, 150.0)
DOOR = (460.0, 783.0, 470.0, 280.0)  # left, right, spring line, head


def grid(card):
    """Frame coordinates of each texel of a card's mask."""
    cy, half = card
    v, u = (np.indices((N, N), dtype=float) + .5) * (2 / N) - 1
    return CX + u * half, cy + v * half


def height(card):
    return (GROUND - card[0]) * S + SILL


def bell(d, width):
    return np.exp(-(d / width) ** 2)


def fbm(rng, octaves=5, base=4):
    """Smooth value noise in [-1, 1]-ish, summed over octaves (bicubic upsampled random grids)."""
    from PIL import Image
    out = np.zeros((N, N))
    for o in range(octaves):
        cells = base * 2 ** o
        grid_ = rng.random((cells + 1, cells + 1)).astype(np.float32)
        layer = np.asarray(Image.fromarray(grid_, mode="F").resize((N, N), Image.BICUBIC), float)
        out += (layer - .5) * 2 * .55 ** o
    return out


def door(x, y, inset=0.0):
    """Signed distance outside the pointed doorway (negative inside), in frame units."""
    left, right, spring, head = DOOR
    half = (right - left) / 2 - inset
    rise = spring - head - inset
    # Each side of the head is an arc centred on the far side's spring line that meets the other at the apex.
    radius = (half * half + rise * rise) / (2 * half)
    dx = abs(x - (left + right) / 2)
    arc = np.hypot(dx + radius - half, np.minimum(y - spring, 0)) - radius
    return np.maximum(np.where(y < spring, arc, dx - half), y - GROUND - inset)


def spline(points, n=1600):
    """Catmull-Rom through the control points, resampled to n points evenly spaced along its length."""
    p = np.asarray(points, float)
    p = np.vstack([2 * p[0] - p[1], p, 2 * p[-1] - p[-2]])
    t = np.linspace(0, 1, 24)[:, None]
    dense = np.vstack([.5 * ((2 * p[i]) + (-p[i - 1] + p[i + 1]) * t + (2 * p[i - 1] - 5 * p[i] + 4 * p[i + 1] - p[i + 2]) * t**2
                             + (-p[i - 1] + 3 * p[i] - 3 * p[i + 1] + p[i + 2]) * t**3) for i in range(1, len(p) - 2)])
    length = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(dense, axis=0).T))])
    at = np.linspace(0, length[-1], n)
    return np.stack([np.interp(at, length, dense[:, 0]), np.interp(at, length, dense[:, 1])], 1), length[-1]


class Strands:
    """Fine strands: positions, distance along their bundle (0 root, 1 tip) and brightness."""

    def __init__(self):
        self.points, self.along, self.weight = [], [], []

    def bundle(self, rng, ctrl, width, count, braid=2.0, root=.08, tip=.25, bright=1.0, wander=0.0):
        centre, length = spline(ctrl)
        s = np.linspace(0, 1, len(centre))
        tangent = np.gradient(centre, axis=0)
        normal = np.stack([-tangent[:, 1], tangent[:, 0]], 1) / (np.hypot(*tangent.T)[:, None] + 1e-9)
        spread = width(s)
        step = length / len(s)
        for k in range(count):
            lane, phase = rng.uniform(-1, 1), rng.uniform(0, 2 * np.pi)
            # Strands braid across the bundle as silk does, crossing their neighbours along the sweep.
            across = .62 * lane + .38 * np.sin(braid * 2 * np.pi * s + phase) * (1 - .3 * abs(lane))
            flutter = 1.6 * np.sin(s * rng.uniform(9, 17) + phase) * s
            # Flame tongues: some strands lick away from the bundle and back.
            flutter += wander * rng.normal() * np.sin(np.pi * np.clip(s * rng.uniform(1, 3) - rng.random(), 0, 1)) ** 2
            p = centre + (across * spread + flutter)[:, None] * normal
            fade = np.clip(s / root, 0, 1) ** .7 * np.clip((1 - s) / tip, 0, 1) ** 1.3
            hot = rng.random() < .16
            self.points.append(p)
            self.along.append(s)
            self.weight.append(fade * (1 - .45 * abs(lane)) * (1.0 if hot else .13) * bright * step)

    def draw(self, card, shade=lambda s: 1.0):
        cy, half = card
        image = np.zeros((N, N))
        texel = 2 * half / N
        for p, s, w in zip(self.points, self.along, self.weight):
            px = (p[:, 0] - CX) / texel + N / 2 - .5
            py = (p[:, 1] - cy) / texel + N / 2 - .5
            for dx, dy in ((0, 0), (0, 1), (1, 0), (1, 1)):
                xx, yy = np.floor(px).astype(int) + dx, np.floor(py).astype(int) + dy
                ok = (xx >= 0) & (xx < N) & (yy >= 0) & (yy < N)
                e = (1 - abs(xx - px)) * (1 - abs(yy - py)) * w / texel * shade(s)
                np.add.at(image, (yy[ok], xx[ok]), e[ok])
        return image


def sheen(image, gain=1.0):
    """Sharp filament cores with a close halo, softly saturated so crossings stay translucent."""
    return 1 - np.exp(-gain * (.55 * image + .45 * eclipse.soften(image, 2)))


def mirror(points, push=1.0, lift=0.0):
    """The right side: mirrored about the centre line, pushed outward and raised a little for asymmetry."""
    return [(CX + (CX - x) * (push if abs(CX - x) > 200 else 1.0), y - lift * max(0, abs(CX - x) - 200) / 400)
            for x, y in points]


def taper(peak, start=.25, end=.06, at=.45):
    return lambda s: np.where(s < at, start + (peak - start) * np.sin(np.pi / 2 * np.clip(s / at, 0, 1)) ** 1.3,
                              end + (peak - end) * np.cos(np.pi / 2 * np.clip((s - at) / (1 - at), 0, 1)) ** 1.1)


# Left half of the frame and wings; the right is mirrored with a slight push and lift.
PILLAR = [(432, 845), (432, 730), (436, 610), (444, 500), (458, 410), (492, 335), (546, 270), (596, 222), (622, 185),
          (626, 152)]
# Short veils that peel off the pillar into the wings, filling the space between the sweeps.
VEILS = ([(440, 380), (380, 400), (318, 440)], [(436, 520), (368, 540), (300, 568)], [(434, 600), (360, 590), (290, 600)],
         [(434, 720), (372, 700), (306, 690)], [(450, 330), (410, 300), (360, 286)])
UPPER = [(452, 468), (398, 515), (318, 548), (236, 540), (168, 496), (126, 420), (116, 330), (130, 238), (163, 163),
         (208, 118), (246, 112), (266, 134)]
HIGH = [(500, 318), (446, 300), (380, 262), (322, 206), (276, 144), (248, 86), (250, 46), (276, 30)]
LOWER = [(446, 655), (388, 628), (302, 606), (206, 600), (118, 612), (58, 642), (32, 686), (52, 722), (92, 724),
         (112, 698)]
LOW = [(440, 790), (388, 752), (312, 716), (236, 704), (172, 714), (138, 744), (150, 770)]
HAIRLINES = ([(322, 318), (246, 236), (170, 150), (112, 80), (82, 44), (66, 70), (90, 90)],
             [(150, 388), (82, 404), (34, 446), (28, 506), (60, 528)],
             [(900, 326), (990, 226), (1086, 132), (1150, 52), (1184, 32), (1196, 70), (1174, 86)],
             [(1094, 520), (1182, 586), (1226, 668), (1212, 726), (1176, 734)],
             [(380, 470), (300, 430), (250, 380), (246, 330)],
             [(880, 640), (980, 682), (1060, 676), (1102, 642)])
# Broken rings: centre, semi-axes, tilt (radians), dash count and phase. They cross in front of the doorway.
RINGS = (((600, 282), (335, 104), -.11, 7, .3), ((640, 566), (305, 92), .12, 5, 1.9))
FLOW = 4  # highlight phases cycled along every strand


def strands(rng):
    frame, wings, left, right = Strands(), Strands(), Strands(), Strands()
    for side, push, lift in ((-1, 1.0, 0.0), (1, 1.035, 14.0)):
        pick = (lambda p: p) if side < 0 else (lambda p: mirror(p, push, lift))
        frame.bundle(rng, pick(PILLAR), lambda s: 46 - 32 * s, 180, braid=2.6, root=.02, tip=.12, bright=.5,
                     wander=24)
        frame.bundle(rng, pick(PILLAR)[:6], lambda s: 30 + 22 * s, 40, braid=1.4, root=.01, tip=.5, bright=.55)  # flame wisps
        out = left if side < 0 else right
        out.bundle(rng, pick(UPPER), taper(84, .3), 110, braid=1.6)
        out.bundle(rng, pick(HIGH), taper(50, .3, .05, .35), 70, braid=2.0, bright=1.15)
        out.bundle(rng, pick(LOWER), taper(62, .3, .08, .4), 80, braid=1.8)
        out.bundle(rng, pick(LOW), taper(30, .25, .08, .35), 34, braid=2.4, bright=.85)
        for veil in VEILS:
            out.bundle(rng, pick(veil), taper(26, .4, .05, .3), 22, braid=1.2, root=.02, tip=.6, bright=.8)
    for part in (left, right):
        wings.points += part.points
        wings.along += part.along
        wings.weight += part.weight
    return frame, wings, left, right


def masks():
    rng = np.random.default_rng(3541)
    frame, wings, left, right = strands(rng)
    x, y = grid(INNER)
    outside = door(x, y)
    inside = np.clip(-outside / 14, 0, 1)
    yield "hollow", np.clip(.5 - outside / 8, 0, 1)
    # The deep: dark streaks flowing up the doorway, brighter toward the floor, in three phases that cycle upward.
    rise = (GROUND - y) / 520
    column = 624 + 30 * np.sin(rise * 4.2 + 1.1) + 14 * np.sin(rise * 9.3)
    warp = fbm(rng, 4, 3)
    for k in range(3):
        # Smoke rising through the deep: warped noise stretched upward, the three phases offset up the doorway.
        cloud = fbm(rng, 6, 3)
        streaks = np.abs(np.sin((x - column) / 9 + 3.0 * warp + 2.2 * cloud + k * 2.1))
        smoke = np.clip(.38 + .62 * cloud, 0, 1) ** 2.2 * (.45 + .55 * (1 - streaks) ** 8)
        body = .3 + .7 * bell(x - column, 60 + 70 * rise)
        yield f"depths{k}", smoke * body * inside * (.2 + .8 * np.clip(1.25 - rise, 0, 1) ** 1.5)
    for k in range(2):
        stars = np.zeros_like(x)
        for _ in range(110):
            sx, sy = rng.uniform(470, 775), rng.uniform(260, 840)
            stars += bell(np.hypot(x - sx, y - sy), rng.uniform(.6, 1.5)) * rng.uniform(.15, .8)
        yield f"stars{k}", stars * inside
    # The floor spiral: a flat vortex of fine arms that turns on its own card.
    vx, vy = grid(VORTEX)
    r, a = np.hypot(vx - CX, vy - VORTEX[0]) / VORTEX[1], np.arctan2(vy - VORTEX[0], vx - CX)
    churn = sum(np.sin(a * f + r * g + rng.random() * 6.28) * w for f, g, w in ((5, 9, .5), (9, 17, .3), (14, 31, .2)))
    arms = sum(bell(np.sin(2 * a + 6.0 * np.log(r + .05) + .5 * churn + j * 2.1), .45 - .08 * j) * (.7 - .2 * j)
               for j in range(3))
    yield "vortex", arms * (.6 + .4 * churn) * bell(r, .5) * np.clip((1 - r) * 6, 0, 1) + .35 * bell(r, .14)
    yield "frame", sheen(frame.draw(SCENE), .7)
    yield "wingsL", sheen(left.draw(SCENE), .8)
    yield "wingsR", sheen(right.draw(SCENE), .8)
    # Restrained bloom around every strand and the twin roots.
    sx, sy = grid(SCENE)
    glow = eclipse.soften(wings.draw(SCENE) + 1.6 * frame.draw(SCENE), 22)
    roots = sum(bell(np.hypot((sx - rx) / 2.4, sy - 830), 26) for rx in (435, CX + (CX - 435)))
    yield "aura", np.clip(1 - np.exp(-.9 * glow), 0, 1) * .8 + .55 * roots
    # Highlights travel from the roots toward the tips: phase k lights the strands near s = (k / FLOW + n) / 3.
    every = Strands()
    for part in (frame, wings):
        every.points += part.points
        every.along += part.along
        every.weight += part.weight
    for k in range(FLOW):
        yield f"flow{k}", sheen(every.draw(SCENE, lambda s, k=k: bell(((s * 3 - k / FLOW) % 1) - .5, .09) * 1.6))
    lines = Strands()
    for k, curve in enumerate(HAIRLINES):
        lines.bundle(rng, curve, lambda s: 2.5 + 0 * s, 3, braid=1.0, root=.15, tip=.3, bright=1.3)
    for k in range(2):
        yield f"flourish{k}", sheen(lines.draw(SCENE, lambda s, k=k: .55 + .45 * np.cos(2 * np.pi * (s * 2 + k / 2))), 1.4)
    for k in range(2):
        rings = Strands()
        for (cx, cy), (ra, rb), tilt, gaps, phase in RINGS:
            a = np.linspace(0, 2 * np.pi, 4000)
            u, v = ra * np.cos(a), rb * np.sin(a)
            p = np.stack([cx + u * np.cos(tilt) - v * np.sin(tilt), cy + u * np.sin(tilt) + v * np.cos(tilt)], 1)
            # A few clean breaks; the second phase shifts them so the cross-fade reads as gaps drifting round.
            open_ = np.ones_like(a)
            for g in range(gaps):
                centre = phase + k * .55 + g * 2 * np.pi / gaps + .4 * np.sin(g * 1.7)
                open_ *= 1 - bell(np.angle(np.exp(1j * (a - centre))), .11 + .06 * (g % 3))
            step = np.hypot(*np.diff(p, axis=0).T).mean()
            rings.points.append(p)
            rings.along.append(a / (2 * np.pi))
            rings.weight.append(open_ * (.7 + .3 * np.sin(3 * a + phase + k)) * step * 1.4)
        line = rings.draw(SCENE)
        yield f"arcs{k}", np.clip(1 - np.exp(-(1.1 * line + .9 * eclipse.soften(line, 3))), 0, 1)
    for k in range(2):
        motes = np.zeros_like(sx)
        for _ in range(90):
            pick = rng.integers(len(wings.points))
            p = wings.points[pick][rng.integers(len(wings.points[pick]))] + rng.normal(0, 22, 2)
            motes += bell(np.hypot(sx - p[0], (sy - p[1]) / rng.uniform(1, 2.2)), rng.uniform(1.1, 2.6)) * rng.uniform(.3, 1)
        yield f"motes{k}", np.clip(motes, 0, 1)
    # Light on wet stone: two bright pools under the roots, broken reflections running toward the viewer.
    pool = np.zeros_like(sx)
    stone = np.clip(.5 + .5 * np.sin(sx / 9.0 + np.sin(sy / 13.0) * 2) * np.sin(sy / 7.0 + np.sin(sx / 17.0) * 2), 0, 1)
    for rx, gain in ((435, 1.0), (CX + (CX - 435), 1.0), (CX, .18)):
        d = sy - GROUND
        pool += gain * bell(np.hypot((sx - rx) / 3.0, d), 16)
        # Broken reflections on wet stone, fading toward the viewer.
        pool += gain * .7 * bell(sx - rx, 34) * np.clip(d / 14, 0, 1) * np.exp(-np.maximum(d, 0) / 60) * stone ** 2
    yield "pool", np.clip(pool, 0, 1)


def wave(period, phase=0.0):
    return f"sin(t*{2 * math.pi / period:.6f}+{phase:.4f})"


def layers():
    # mask, RGB radiance, half extent, rotation, gain, centre height, rise (world units, loops on its own clock)
    inner, scene, vortex = INNER[1] * S, SCENE[1] * S, VORTEX[1] * S
    yield "hollow", (.008, .008, .026), f"{inner}", "0.0", "0.97", height(INNER), None
    for k in range(3):
        yield (f"depths{k}", (.62, .56, 1.12), f"{inner}", "0.0",
               f"0.42+0.3*cos(t*{2 * math.pi / 4:.6f}-{2 * math.pi * k / 3:.4f})", height(INNER), None)
    for k in range(2):
        yield f"stars{k}", (.9, .88, 1.3), f"{inner}", "0.0", f"0.7+0.3*{wave(3, k * math.pi)}", height(INNER), None
    yield ("vortex", (.62, .56, 1.2), f"{vortex}*(1.0+0.03*{wave(6)})", f"-t*{2 * math.pi / LOOP:.6f}",
           f"0.85+0.12*{wave(4)}", height(VORTEX), None)
    yield "aura", (.42, .27, .09), f"{scene}", "0.0", f"0.55+0.06*{wave(6)}", height(SCENE), None
    yield "frame", (1.45, 1.32, 1.05), f"{scene}*(1.0+0.004*{wave(6)})", "0.0", f"1.0+0.07*{wave(6)}", height(SCENE), None
    for name, phase in (("wingsL", 0.0), ("wingsR", 1.3)):
        # Breath and a slow sway about the scene centre; the two sides drift out of step.
        sway = f"{'-' if name == 'wingsL' else ''}0.011*{wave(6, phase)}"
        yield (name, (1.3, 1.17, .95), f"{scene}*(1.0+0.009*{wave(6, phase)})", sway,
               f"0.96+0.05*{wave(4, phase)}", height(SCENE), None)
    for k in range(FLOW):
        pulse = f"pow(max(0.0, cos(t*{2 * math.pi / 2:.6f}-{2 * math.pi * k / FLOW:.4f})), 3.0)"
        yield f"flow{k}", (1.75, 1.62, 1.30), f"{scene}", "0.0", f"0.6*{pulse}", height(SCENE), None
    for k in range(2):
        yield (f"flourish{k}", (1.3, 1.0, .55), f"{scene}", f"0.006*{wave(12, k)}",
               f"0.6+0.4*{wave(6, k * math.pi)}", height(SCENE), None)
    for k, period in enumerate((12, 6)):
        yield (f"arcs{k}", (1.6, 1.38, .9), f"{scene}*(1.0+0.012*{wave(period, k)})",
               f"{'-' if k else ''}0.045*{wave(12, k * 2.0)}", f"0.75+0.25*{wave(4, k * math.pi)}", height(SCENE), None)
    for k, (mask, period, phase, turn) in enumerate((("motes0", 4, 0.0, 0.0), ("motes1", 4, .5, 0.0),
                                                      ("motes0", 6, .25, math.pi), ("motes1", 3, .7, math.pi))):
        life = f"frac(t/{period:.1f}+{phase})"
        yield (mask, (1.6, 1.25, .66), f"{scene}", f"{turn:.5f}", f"0.9*sin(3.14159*{life})", height(SCENE),
               f"0.85*{life}")
    yield "pool", (1.7, 1.2, .55), f"{scene}", "0.0", f"0.82+0.12*{wave(3)}", height(SCENE), None


def evolve(kind, spec):
    name, (red, green, blue), size, rotation, gain, centre, rise = spec
    if name.startswith(("wings", "motes", "flow", "flourish", "arcs")):
        gain = f"({gain})*saturate((opening-0.25)*1.8)"  # the wings unfurl once the arch has opened
    up = f"{centre:.5f}" + (f"+{rise}" if rise else "")
    near = TOWARD.get(name, 0.0)
    return f"""#kind {kind}
{eclipse.EXTERNS}
float t = effect.age();
float close = min(1.0, self._5 + ((ObjectState >= 3 || !effect.isRunning()) ? effect.dt * 2.42 : 0.0));
self._5 = close;
float rise = ObjectState == 2 ? 1.0 : saturate(t * 1.78);
float opening = rise*rise*(3.0-2.0*rise);
float scale = {eclipse.PORTAL_SCALE}*(0.055+0.945*opening)*(1.0-close*close);
self._9 = xform_l2w_f_masked(self._4, 17) + (view.axisUp(0)*({up}) - view.axisForward(0)*{near})*scale;
self._A = ({size})*scale;
self._B = {rotation};
self._C = float4({red}, {green}, {blue}, 1.0);
self._D = ({gain})*(1.0-saturate((close-0.86)*7.15));
self._E = effect.isRenderingEnabled();
self.kill(close >= 1.0);
"""


# World units toward the camera: the pool lies on the floor in front of the doorway (a card through the portal would
# sink below the floor), and the rings cross in front of the wings.
TOWARD = {"pool": 7.0, "arcs0": 1.2, "arcs1": 1.6}


def depth(name):
    # The doorway sorts behind its glow and the rings, the ground pool behind everything.
    return {"pool": -1.0, "hollow": -.6, "depths0": -.4, "depths1": -.4, "depths2": -.4, "stars0": -.35,
            "stars1": -.35, "vortex": -.3, "aura": -.2}.get(name, 0.0)


def particles():
    return eclipse.particles(list(layers()), evolve, MASK, "Wake", ("hollow",), depth, (.42, .33, .22))


def bind(definition, effect):
    """Append the Wake as variant 4 of a portal definition, with its effect and mask textures as dependencies."""
    unit = json.loads(definition)
    root = next(e for e in unit["entities"] if e["name"] == "entity_root")
    variants = next(c["vfx"] for c in root["components"] if c["type"] == "VfxVariantComponent")
    assert len(variants) == VARIANT, "variant 4 follows Black Invader (3)"
    path = OUTPUT.relative_to(ROOT / "files").as_posix()
    variants.append(dict(variants[0], name=f"entity_root_VfxVariant_vfx_{VARIANT}", filename=path))
    dependencies = unit["dependencies"]
    dependencies["particles"].append({"path": path})
    textures = {p["string"] for r in eclipse.graph.load(effect).renderers for p in r.props.values()
                if p["type"] == "texture" and p["string"]}
    existing = {d["path"] for d in dependencies["textures"]}
    dependencies["textures"].extend({"path": name} for name in sorted(textures - existing))
    return (json.dumps(unit, separators=(",", ":")) + "\n" * definition.endswith(b"\n")).encode()


def unbind(definition):
    """The definition as it was before bind(): the inverse the generator and its test start from."""
    unit = json.loads(definition)
    root = next(e for e in unit["entities"] if e["name"] == "entity_root")
    del next(c["vfx"] for c in root["components"] if c["type"] == "VfxVariantComponent")[VARIANT:]
    dependencies = unit["dependencies"]
    dependencies["particles"] = [d for d in dependencies["particles"] if not d["path"].endswith(OUTPUT.name)]
    dependencies["textures"] = [d for d in dependencies["textures"] if not d["path"].startswith(MASK)]
    return (json.dumps(unit, separators=(",", ":")) + "\n" * definition.endswith(b"\n")).encode()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--verify", action="store_true", help="Check the committed effect, masks and bindings")
    args = parser.parse_args()
    data = particles()
    bound = [bind(unbind(path.read_bytes()), data) for path in DEFINITIONS]
    if args.verify:
        if OUTPUT.read_bytes() != data or [p.read_bytes() for p in DEFINITIONS] != bound:
            raise SystemExit("Regenerate the Archangel's Wake effect and bindings")
    else:
        for old in (DATA / MASK.removeprefix("data/")).glob("*.texture"):
            old.unlink()  # a mask a later layout dropped
        eclipse.write_masks(DATA, MASK, masks)
        OUTPUT.write_bytes(data)
        for path, text in zip(DEFINITIONS, bound):
            path.write_bytes(text)

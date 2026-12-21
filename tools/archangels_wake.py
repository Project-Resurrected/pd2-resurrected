"""Build the Archangel's Wake portal (#3541) with the pinned AssetKit. Run from the repository root.

A pointed arch of flame-like gold strands flares from bright roots and ends in a fine crown tuft. From its crown a
long silk sweep per side cascades down, then rises in a serpentine S that curls back inward; a lower sweep runs out
from under each root. The silk is grey-lilac gauze led by white threads with sparse gold strands. The deep violet
doorway holds rising nebula filaments, stars and a dim floor eddy. Broken gold rings: fragments behind the arch's
head, one sweep in front; light pools on the ground. Every shape is a bundle of curved strands drawn into BC4 masks, shown on camera-facing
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
# doorway x 446-802 under a pointed head at y 270, its crown tuft above y 182. S world units per frame unit.
S, CX, GROUND, SILL = .0145, 624.0, 845.0, -3.55
# Cards: (centre y, half extent) in frame units. The scene card holds the wings, the inner one the doorway.
SCENE, INNER, VORTEX = (520.0, 650.0), (555.0, 330.0), (775.0, 170.0)
RING_BACK, RING_FRONT = (300.0, 360.0), (470.0, 360.0)
DOOR = (446.0, 802.0, 480.0, 270.0)  # left, right, spring line, head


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

    def bundle(self, rng, ctrl, width, count, braid=2.0, root=.08, tip=.25, bright=1.0, wander=0.0, edge=0.0, hot=.16,
               jag=0.0):
        """count strands along a spline. edge > 0 crowds them toward one side (a leading edge); jag cuts each strand's
        tip at its own length, for uneven flame ends."""
        centre, length = spline(ctrl)
        s = np.linspace(0, 1, len(centre))
        tangent = np.gradient(centre, axis=0)
        normal = np.stack([-tangent[:, 1], tangent[:, 0]], 1) / (np.hypot(*tangent.T)[:, None] + 1e-9)
        spread = width(s)
        for k in range(count):
            lane, phase = rng.uniform(-1, 1), rng.uniform(0, 2 * np.pi)
            if edge:
                lane = np.clip(1 - abs(rng.normal(0, edge)), -1, 1)
            # Strands braid across the bundle as silk does, crossing their neighbours along the sweep.
            across = .62 * lane + .38 * np.sin(braid * 2 * np.pi * s + phase) * (1 - .3 * abs(lane))
            flutter = 1.6 * np.sin(s * rng.uniform(9, 17) + phase) * s
            # Flame tongues: some strands lick away from the bundle and back.
            flutter += wander * rng.normal() * np.sin(np.pi * np.clip(s * rng.uniform(1, 3) - rng.random(), 0, 1)) ** 2
            p = centre + (across * spread + flutter)[:, None] * normal
            end = 1 - jag * rng.random() ** 1.5
            fade = np.clip(s / root, 0, 1) ** .7 * np.clip((end - s) / (tip * end), 0, 1) ** 1.3
            # Resample at even half-unit spacing along the strand itself: an outer lane on a tight turn stretches (it
            # would draw as dots) and an inner one folds (it would pile up), so weight is per unit of its own length.
            run = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(p, axis=0).T))])
            at = np.arange(0, run[-1], .5)
            self.points.append(np.stack([np.interp(at, run, p[:, 0]), np.interp(at, run, p[:, 1])], 1))
            self.along.append(np.interp(at, run, s))
            self.weight.append(np.interp(at, run, fade) * (1 - .45 * abs(lane)) * (1.0 if rng.random() < hot else .13)
                               * bright * .5)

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


def taper(peak, start=.25, end=.06, at=.45):
    return lambda s: np.where(s < at, start + (peak - start) * np.sin(np.pi / 2 * np.clip(s / at, 0, 1)) ** 1.3,
                              end + (peak - end) * np.cos(np.pi / 2 * np.clip((s - at) / (1 - at), 0, 1)) ** 1.1)


def merge(*parts):
    out = Strands()
    for part in parts:
        out.points += part.points
        out.along += part.along
        out.weight += part.weight
    return out


def flip(points, squeeze=1.0, drop=0.0):
    """The left side from the right: mirrored about the centre line, slightly narrower and lower, so the wings differ."""
    return [(CX - (x - CX) * (squeeze if abs(x - CX) > 220 else 1.0), y + drop * max(0, abs(x - CX) - 220) / 400)
            for x, y in points]


# Right half, drawn as the reference shows it; the left is flipped with a small asymmetry.
PILLAR = [(868, 845), (838, 770), (826, 640), (820, 520), (806, 420), (770, 336), (712, 266), (656, 216), (628, 182),
          (624, 150)]
# Roots flare along the ground and lick up the outside of the pillar.
ROOTS = ([(848, 846), (898, 836), (948, 842), (996, 858)], [(854, 842), (890, 804), (914, 750), (922, 680)],
         [(844, 846), (808, 836), (782, 850)], [(858, 846), (914, 820), (964, 804), (1008, 808)],
         [(850, 846), (878, 790), (884, 730), (876, 650)])
# The long silk sweep: from the crown down the arch, a dip, then up and out in an S that curls back inward.
SWEEP = [(632, 205), (700, 292), (800, 400), (862, 470), (906, 520), (940, 536), (976, 508), (1010, 438), (1082, 384), (1150, 336),
         (1186, 272), (1180, 218), (1140, 160), (1074, 122), (1000, 105)]
# The grounded lower sweep: from under the root out and up, to the edge, then curling under.
LOWER = [(828, 790), (943, 631), (1073, 533), (1181, 521), (1238, 607), (1212, 683), (1143, 680)]
# Fine gold curls off the sweeps' tips.
CURLS = ([(1004, 108), (1066, 64), (1124, 30), (1162, 36), (1170, 70), (1146, 84)],
         [(1150, 680), (1110, 700), (1090, 736), (1110, 758)],
         [(1176, 230), (1214, 190), (1236, 214), (1222, 238)])
# Rings: centre, semi-axes, tilt (radians) and the angle spans (degrees, y down) each keeps; the rest is cut away.
BACK = ((624, 318), (318, 150), -.04, ((186, 238), (248, 292), (300, 346)))
FRONT = ((628, 470), (318, 196), .06, ((150, 196), (14, 66), (76, 128), (334, 352)))
FLOW = 4  # highlight phases travelling along every strand
INNER_SPAN = 12  # the starry hollow reaches under the pillars' inner strands


def side(rng, flipped):
    pick = (lambda p: flip(p, .95, 12)) if flipped else (lambda p: p)
    frame, gauze, threads, gold = Strands(), Strands(), Strands(), Strands()
    frame.bundle(rng, pick(PILLAR), lambda s: 18 + 46 * np.exp(-s * 9) + 10 * (1 - s), 170, braid=2.6, root=.01,
                 tip=.16, bright=.5, wander=18, jag=.08)
    frame.bundle(rng, pick(PILLAR)[5:], lambda s: 10 + 14 * s, 40, braid=1.4, root=.05, tip=.5, bright=.5, wander=12,
                 jag=.35)  # the crown tuft
    for root in ROOTS:
        frame.bundle(rng, pick(root), lambda s: 8 + 10 * s, 34, braid=1.2, root=.02, tip=.6, bright=.8, wander=10, jag=.45)
    for curve, peak, count, turn in ((SWEEP, 95, 320, .41), (LOWER, 75, 240, .79)):
        # The silk gathers where it turns, so its strands round the bend instead of folding over each other.
        width = lambda s, peak=peak, turn=turn: taper(peak, .15, .03, .55)(s) * (1 - .6 * bell(s - turn, .07))
        gauze.bundle(rng, pick(curve), width, count, braid=1.3, root=.06, tip=.35, bright=.6, hot=0.0, wander=14)
        threads.bundle(rng, pick(curve), width, count // 10, braid=1.1, root=.05, tip=.3, bright=.8, edge=.22, hot=.35)
        gold.bundle(rng, pick(curve), width, 3, braid=1.7, root=.1, tip=.25, bright=.5, hot=1.0, wander=10)
    for curve in CURLS:
        gold.bundle(rng, pick(curve), lambda s: 1.5 + 0 * s, 2, braid=1.0, root=.1, tip=.45, bright=.45, hot=1.0)
    return frame, gauze, threads, gold


def ring(spec, card):
    """Tapered, varying-width metallic fragments of one ellipse, a bright edge line on each."""
    (cx, cy), (ra, rb), tilt, spans = spec
    out = Strands()
    for lo, hi in spans:
        a = np.radians(np.linspace(lo, hi, 900))
        u, v = ra * np.cos(a), rb * np.sin(a)
        p = np.stack([cx + u * np.cos(tilt) - v * np.sin(tilt), cy + u * np.sin(tilt) + v * np.cos(tilt)], 1)
        along = np.linspace(0, 1, len(a))
        tangent = np.gradient(p, axis=0)
        normal = np.stack([-tangent[:, 1], tangent[:, 0]], 1) / (np.hypot(*tangent.T)[:, None] + 1e-9)
        width = 3.2 * np.sin(np.pi * along) ** .8 * (.55 + .45 * np.sin(along * 7 + lo))
        step = np.hypot(*np.diff(p, axis=0).T).mean()
        for lane in np.linspace(-1, 1, 7):
            shine = 1.6 if lane > .6 else .55  # the lit edge
            out.points.append(p + (lane * width)[:, None] * normal)
            out.along.append(along)
            out.weight.append(np.clip(np.sin(np.pi * along) * 3, 0, 1) * shine * step * .45)
    image = out.draw(card)
    return 1 - np.exp(-(1.2 * image + .5 * eclipse.soften(image, 2)))


def masks():
    rng = np.random.default_rng(3541)
    right = side(rng, False)
    left = side(rng, True)
    frame = merge(right[0], left[0])
    x, y = grid(INNER)
    outside = door(x, y)
    inside = np.clip(-(outside - INNER_SPAN) / 14, 0, 1)
    yield "hollow", np.clip(.5 - (outside - INNER_SPAN) / 8, 0, 1)
    rise = (GROUND - y) / 520
    warp = fbm(rng, 4, 3)
    for k in range(3):
        # Nebula filaments rising on a diagonal, with wide dark gaps; three phases offset along the rise.
        cloud = fbm(rng, 6, 3)
        lean = (x - CX) * .55 + (GROUND - y) * .8
        filaments = np.abs(np.sin(lean / 24 + 5.0 * warp + 2.6 * cloud + k * 2.1)) ** 14 * np.clip(.2 + fbm(rng, 3, 3), 0, 1)
        smoke = np.clip(.3 + .7 * cloud, 0, 1) ** 3
        yield f"depths{k}", (.25 * smoke + .75 * smoke * filaments + .5 * filaments * np.clip(cloud + .2, 0, 1) ** 2) * inside \
            * (.35 + .65 * np.clip(1.2 - rise, 0, 1))
    stars = np.zeros_like(x)
    for _ in range(140):
        sx, sy = rng.uniform(450, 795), rng.uniform(220, 845)
        stars += bell(np.hypot(x - sx, y - sy), rng.uniform(.5, 1.2)) * rng.uniform(.1, .7)
    yield "stars", stars * inside
    # A dim, wispy eddy on the doorway floor.
    vx, vy = grid(VORTEX)
    r, a = np.hypot(vx - CX, vy - VORTEX[0]) / VORTEX[1], np.arctan2(vy - VORTEX[0], vx - CX)
    churn = fbm(rng, 5, 4)
    arms = bell(np.sin(2 * a + 5.0 * np.log(r + .08) + 2.2 * churn), .5)
    yield "vortex", arms * np.clip(.4 + .6 * churn, 0, 1) * bell(r, .55) * np.clip((1 - r) * 5, 0, 1)
    yield "frame", sheen(frame.draw(SCENE), .75)
    for name, part in (("R", right), ("L", left)):
        _, gauze, threads, _ = part
        body = gauze.draw(SCENE)
        # Gauze: the silk's soft body, its strands blurred together.
        yield f"gauze{name}", 1 - np.exp(-.9 * (.6 * body + .4 * eclipse.soften(body, 3)))
        yield f"threads{name}", sheen(threads.draw(SCENE), .9)
    yield "gold", sheen(merge(right[3], left[3]).draw(SCENE), .8)
    sx, sy = grid(SCENE)
    wings = merge(right[1], left[1])
    glow = eclipse.soften(wings.draw(SCENE) * .5 + 1.6 * frame.draw(SCENE), 22)
    roots = sum(bell(np.hypot((sx - rx) / 2.6, sy - 836), 24) for rx in (CX + (CX - 818) * .95, 818))
    yield "aura", np.clip(1 - np.exp(-.9 * glow), 0, 1) * .75 + .5 * roots
    # Highlights travel from the roots toward the tips: phase k lights strands near s = (k / FLOW + n) / 2.
    every = merge(frame, right[2], left[2])
    for k in range(FLOW):
        yield f"flow{k}", sheen(every.draw(SCENE, lambda s, k=k: bell(((s * 2 - k / FLOW) % 1) - .5, .16)), 1.0)
    back = ring(BACK, RING_BACK)
    bx, by = grid(RING_BACK)
    # Behind the arch: cut where the frame's strands pass in front.
    occluder = eclipse.soften(frame.draw(RING_BACK), 3)
    yield "arcs0", back * np.exp(-6 * occluder)
    yield "arcs1", ring(FRONT, RING_FRONT)
    motes = np.zeros_like(sx)
    for _ in range(46):
        pick = rng.integers(len(wings.points))
        p = wings.points[pick][rng.integers(len(wings.points[pick]))] + rng.normal(0, 16, 2)
        motes += bell(np.hypot(sx - p[0], sy - p[1]), rng.uniform(.8, 1.6)) * rng.uniform(.2, .8)
    yield "motes", np.clip(motes, 0, 1)
    # Light on wet stone: two pools under the roots and broken reflections running toward the viewer.
    pool = np.zeros_like(sx)
    stone = np.clip(.5 + .5 * np.sin(sx / 9.0 + np.sin(sy / 13.0) * 2) * np.sin(sy / 7.0 + np.sin(sx / 17.0) * 2), 0, 1)
    for rx, gain in ((CX + (CX - 818) * .95, 1.0), (818, 1.0), (CX, .12)):
        d = sy - GROUND
        pool += gain * bell(np.hypot((sx - rx) / 3.0, d), 16)
        pool += gain * .7 * bell(sx - rx, 34) * np.clip(d / 14, 0, 1) * np.exp(-np.maximum(d, 0) / 60) * stone ** 2
    yield "pool", np.clip(pool, 0, 1)


def wave(period, phase=0.0):
    return f"sin(t*{2 * math.pi / period:.6f}+{phase:.4f})"


def ease(period, phase=0.0):
    """0..1 and back, smoothly (a raised cosine)."""
    return f"(0.5-0.5*cos(t*{2 * math.pi / period:.6f}+{phase:.4f}))"


def layers():
    # mask, RGB radiance, half extent, rotation, gain, centre height, rise (world units, loops on its own clock)
    inner, scene, vortex = INNER[1] * S, SCENE[1] * S, VORTEX[1] * S
    yield "hollow", (.008, .008, .026), f"{inner}", "0.0", "0.97", height(INNER), None
    for k in range(3):
        # Each phase eases in and out a third of a cycle after the last: a slow, continuous rise.
        yield (f"depths{k}", (.5, .46, 1.0), f"{inner}", "0.0", f"0.35+0.7*{ease(6, -2 * math.pi * k / 3)}",
               height(INNER), f"0.25*frac(t/6.0+{k / 3:.4f})")
    yield "stars", (.85, .84, 1.2), f"{inner}", "0.0", f"0.75+0.2*{wave(4)}", height(INNER), None
    yield ("vortex", (.36, .32, .8), f"{vortex}*(1.0+0.04*{wave(6)})", f"-t*{2 * math.pi / LOOP:.6f}",
           f"0.42+0.1*{wave(4)}", height(VORTEX), None)
    yield "aura", (.42, .28, .1), f"{scene}", "0.0", f"0.55+0.05*{wave(6)}", height(SCENE), None
    yield "frame", (1.45, 1.32, 1.05), f"{scene}*(1.0+0.004*{wave(6)})", "0.0", f"1.0+0.06*{wave(6)}", height(SCENE), None
    for name, phase in (("R", 0.0), ("L", 1.3)):
        # Breath and a slow sway about the scene centre; the two sides drift out of step.
        sway = f"{'-' if name == 'L' else ''}0.010*{wave(6, phase)}"
        size = f"{scene}*(1.0+0.008*{wave(6, phase)})"
        yield f"gauze{name}", (.42, .40, .58), size, sway, f"0.9+0.06*{wave(4, phase)}", height(SCENE), None
        yield f"threads{name}", (1.3, 1.27, 1.18), size, sway, f"0.95+0.05*{wave(4, phase + 1)}", height(SCENE), None
    yield "gold", (1.35, 1.08, .6), f"{scene}*(1.0+0.008*{wave(6, .6)})", "0.0", f"0.85+0.15*{wave(3)}", height(SCENE), None
    for k in range(FLOW):
        # Phases overlap with eased gains, so a highlight glides along the strands instead of blinking.
        yield (f"flow{k}", (1.5, 1.42, 1.2), f"{scene}", "0.0", f"0.35*pow({ease(3, -2 * math.pi * k / FLOW)}, 2.0)",
               height(SCENE), None)
    back, front = RING_BACK[1] * S, RING_FRONT[1] * S
    yield ("arcs0", (1.55, 1.18, .6), f"{back}*(1.0+0.01*{wave(6)})", f"0.035*{wave(12)}", f"0.85+0.15*{wave(4)}",
           height(RING_BACK), None)
    yield ("arcs1", (1.7, 1.3, .66), f"{front}*(1.0+0.012*{wave(6, 2)})", f"-0.03*{wave(12, 1)}",
           f"0.9+0.1*{wave(4, 1.5)}", height(RING_FRONT), None)
    for mask, period, phase, turn in (("motes", 4, 0.0, 0.0), ("motes", 6, .5, math.pi), ("motes", 3, .25, 1.7)):
        life = f"frac(t/{period:.1f}+{phase})"
        yield (mask, (1.4, 1.1, .6), f"{scene}", f"{turn:.5f}", f"0.6*sin(3.14159*{life})", height(SCENE),
               f"0.6*{life}")
    yield "pool", (1.6, 1.15, .52), f"{scene}", "0.0", f"0.82+0.1*{wave(3)}", height(SCENE), None


def evolve(kind, spec):
    name, (red, green, blue), size, rotation, gain, centre, rise = spec
    if name.startswith(("gauze", "threads", "gold", "motes", "flow", "arcs")):
        gain = f"({gain})*saturate((opening-0.25)*1.8)"  # the wings unfurl once the arch has opened
    up = f"{centre:.5f}" + (f"+{rise}" if rise else "")
    near = TOWARD.get(name, BASE_TOWARD)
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


# World units toward the camera. Every card leans back with the view, so its lowest strands would sink below the floor;
# the pool lies on the floor in front of the doorway, the front ring crosses before the wings, the back ring behind.
BASE_TOWARD = 3.0
TOWARD = {"pool": 7.0, "arcs0": 2.0, "arcs1": 4.5}


def depth(name):
    # The doorway sorts behind its glow and the rings, the ground pool behind everything.
    return {"pool": -1.0, "hollow": -.6, "depths0": -.4, "depths1": -.4, "depths2": -.4, "stars": -.35,
            "vortex": -.3, "aura": -.2, "arcs0": -.1}.get(name, 0.0)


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

"""Build the Archangel's Wake portal (#3541) with the pinned AssetKit. Run from the repository root.

Each sweep is a series of overlapping billboard masks, posed along a spline by
the native particle scripts. Angles, light and drift share a twelve second loop.
"""
import argparse
import json
import math

import numpy as np

import solar_eclipse as eclipse

ROOT = eclipse.ROOT
DATA = eclipse.DATA
# Both object 59 and entrance 60 need a ready stream on the very first cast.
# A new filename starts an asynchronous load even when listed as a dependency.
OUTPUT = eclipse.RETAINED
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
    cy, half = card[:2]
    v, u = (np.indices((N, N), dtype=float) + .5) * (2 / N) - 1
    return (card[2] if len(card) == 3 else CX) + u * half, cy + v * half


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
        layer = np.asarray(Image.fromarray(grid_).resize((N, N), Image.BICUBIC), float)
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
        cy, half = card[:2]
        image = np.zeros((N, N))
        texel = 2 * half / N
        for p, s, w in zip(self.points, self.along, self.weight):
            px = (p[:, 0] - (card[2] if len(card) == 3 else CX)) / texel + N / 2 - .5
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


# The two sheets on each side turn at different heights. Each knot carries the
# half-width of the silk. Narrow waists are folds where it turns edge-on.
SILK = {
    "upperL": [(624, 173, 2), (596, 240, 16), (511, 303, 29), (448, 418, 35),
               (381, 506, 23), (288, 537, 24), (226, 493,  40), (210, 408, 54),
               (165, 321, 19), (129, 240, 13), (142, 164, 7), (190, 119, 3), (239, 127, 0)],
    "upperR": [(620, 177, 1), (650, 240, 19), (744, 301, 26), (802, 417, 35),
               (870, 500, 28), (945, 538, 38), (1000, 493, 44), (1039, 411, 52),
               (1131, 353, 33), (1186, 290, 35), (1174, 193, 18), (1112, 127, 6), (1041, 111, 0)],
    "lowerL": [(249, 841, 1), (339, 823, 19), (393, 751,  30), (373, 677, 39),
               (291, 618, 26), (204, 535, 20), (113, 506, 38), ( 40, 548, 36),
               (10, 627, 14), (29, 681, 6), (80, 691, 2), (105, 658, 0)],
    "lowerR": [(987, 843, 1), (894, 817, 19), (842, 743,  30), (860, 670, 32),
               (947, 620, 28), (1022, 560, 22), (1101, 535, 19), (1192, 578, 32),
               (1243, 665, 16), (1241, 734, 8), (1206, 760, 3), (1170, 737, 0)],
}
# Secondary hems and the finer, freely curling gold drawn away from the crests.
HEMS = {
    "upperL": [(435, 455), (366, 506), (301, 481), (251, 379), (171, 329), (81, 285), (83, 229)],
    "upperR": [(819, 451), (895, 509), (951, 478), (1017, 369), (1134, 292), (1166, 203), (1132, 142)],
    "lowerL": [(435, 771), (358, 687), (281, 682), (199, 647), (142, 585), (72, 552), (12, 584)],
    "lowerR": [(817, 786), (875, 694), (946, 656), (1007, 670), (1097, 612), (1209, 620), (1250, 669)],
}
FILIGREE = {
    "upperL": [[(342, 450), (278, 416), (245, 280), (117, 193), (94, 131), (137, 74), (207, 54)],
               [(248, 444), (135, 345), (40, 300), (14, 236), (43, 188), (130, 178), (222, 206)]],
    "upperR": [[(893, 389), (932, 343), (981, 264), (1090, 218), (1154, 142), (1173, 69),
                (1155, 32), (1114, 23), (1096, 60)],
               [(962, 425), (1063, 335), (1198, 298), (1233, 233), (1187, 185), (1090, 112), (985, 104), (974, 144)]],
    "lowerL": [[(378, 746), (316, 643), (186, 651), (57, 595), (4, 504), (21, 395), (112, 382), (213, 441)]],
    "lowerR": [[(862, 761), (925, 665), (1011, 678), (1124, 593), (1217, 553), (1240, 488),
                (1215, 442), (1176, 425)], [(1034, 510), (1116, 502), (1194, 520), (1239, 493), (1247, 551), (1163, 586)]],
}
# Trace the visible faces separately. The back crescent rises to the right and
# ends in a short hooked return. The near lip crosses BELOW the arch shoulders.
# Tuples give the thickness of the facet followed by points on its spine.
CROWN = (
    (7, (295, 363), (305, 344), (323, 321), (341, 304), (362, 288)),
    (5, (384, 272), (425, 249), (477, 228), (529, 207), (569, 197)),
    (8, (388, 285), (419, 264), (462, 245)),
    (3, (455, 243), (497, 225), (544, 209), (608, 195)),
    (3, (663, 190), (679, 188)),
    (3, (710, 192), (740, 194), (771, 199), (793, 207)),
    (6, (742, 188), (770, 192), (793, 199)),
    (5, (808, 210), (811, 224), (805, 238), (796, 249)),
    (2, (803, 217), (805, 230), (790, 248)),
    (5, (397, 378), (422, 362), (457, 342)),
)
LIP = (
    (3, (461, 419), (503, 379), (551, 354), (600, 340)),
    (2, (614, 349), (625, 351)),
    (2, (651, 356), (687, 367), (730, 389), (775, 425)),
    (5, (817, 328), (851, 347), (880, 372), (896, 391)),
    (7, (907, 405), (916, 434), (917, 462), (913, 484)),
    (3, (909, 421), (913, 452), (904, 489), (887, 523), (857, 556)),
    (5, (901, 506), (886, 534), (865, 562)),
    (4, (849, 579), (808, 606), (759, 631), (707, 651)),
    (2, (800, 604), (755, 626)),
    (2, (687, 654), (674, 657)),
    (1, (649, 661), (621, 665), (595, 665)),
    (3, (567, 662), (535, 657), (487, 644)),
    (4, (541, 654), (494, 645), (445, 622), (399, 595)),
    (6, (386, 585), (353, 546), (343, 511), (344, 481)),
    (2, (379, 570), (354, 531), (347, 497), (349, 455), (366, 415)),
    (6, (348, 451), (358, 425), (377, 397)),
)
FLOW = 4


def arch(rng):
    fire = Strands()
    for sign in (1, -1):
        def reflect(path):
            return [(CX + sign * (x - CX), y) for x, y in path]

        pillar = [(799, 852), (789, 802), (799, 686), (795, 539), (777, 415),
                  (735, 332), (677, 281), (629, 222), (624, 151)]
        fire.bundle(rng, reflect(pillar), lambda s: 22 + 38 * np.exp(-s * 18) + 6 * np.sin(12 * s),
                    172, braid=3.3, root=.014, tip=.15, bright=.68, wander=22, jag=.07)
        for curve in ([(923, 856), (858, 839), (818, 816), (809, 750), (815, 601), (794, 475)],
                      [(734, 844), (774, 838), (784, 778), (779, 716), (792, 605)],
                      [(1005, 810), (947, 826), (882, 797), (851, 725), (896, 665)],
                      [(800, 531), (821, 416), (784, 320), (705, 269), (645, 224), (633, 140)],
                      [(767, 400), (723, 314), (665, 286), (624, 271), (593, 279)]):
            fire.bundle(rng, reflect(curve), taper(15, 3, 9), 38, braid=1.7, root=.12, tip=.38,
                        bright=.63, wander=15, jag=.24)
    # Needle flames above the crown
    for tip in ([(605, 232), (618, 203), (624, 169), (639, 139)],
                [(635, 220), (616, 201), (599, 163)]):
        trace(fire, tip, 2, 4)
    return fire


def trace(group, path, width, light, fade=True):
    """A fine specular ridge with an irregular, translucent metal face."""
    p, length = spline(path, 640)
    s = np.linspace(0, 1, len(p))
    dx, dy = np.gradient(p, axis=0).T
    normal = np.stack([-dy, dx], axis=1) / np.hypot(dx, dy)[:, None]
    edge = np.sin(np.pi * s) ** .7 if fade else .72 + .28 * np.sin(4 * s)
    for offset in (-.5, -.15, .15, .5):
        group.points.append(p + normal * (width * offset * edge)[:, None])
        group.along.append(s)
        glint = (.6 + .4 * np.sin(s * 17 + length)) ** 5
        group.weight.append(light * edge * length / len(p) * (.78 if offset == -.5 else .13 + .54 * glint))


def halo(facets, card):
    group = Strands()
    for width, *path in facets:
        trace(group, path, width, min(1, width * .28), False)
    image = group.draw(card)
    return sheen(image, 1.8) + .32 * eclipse.soften(image, 8)


# Each sheet carries a different travelling bend and a shorter returning fold.
# Phase, cycles per loop, spatial cycles, undertow cycles, opening delay.
CURRENT = {
    "upperL": (.24, 3, 1.29, 5, .085),
    "upperR": (1.59, 4, 1.42, 3, .055),
    "lowerL": (3.97, 4, 1.14, 5, .125),
    "lowerR": (2.83, 3, 1.25, 4, .155),
}


def joints(name):
    if name.startswith("hem"):
        return spline(HEMS[name[3:]], 6)[0]
    count = 12 if name.startswith("upper") else 9
    return spline([k[:2] for k in SILK[name]], count + 1)[0]


def stations(name):
    path = joints(name)
    count = len(path) - 1
    for i, (x, y) in enumerate((path[:-1] + path[1:]) / 2):
        yield name + str(i), (y, 205. if name.startswith("hem") else 164., x), (i + .5) / count, count


def current(name, path):
    """Fit a closed flexing centreline to the rest lengths before compiling.
    The samples are only joint positions. The game evaluates the resulting
    periodic curves continuously, including between samples.
    """
    phase, speed, cycles, undertow, _ = CURRENT[name]
    upper = name.startswith("upper")
    sign = 1 if name.endswith("R") else -1
    u = np.linspace(0, 1, len(path))
    t = np.arange(96)[:, None] * math.tau / 96
    # An accelerating crest, then a slower curling return. The shorter wave
    # and the changing speed keep the crests from marching in lockstep.
    bend = speed * t + phase - math.tau * cycles * u ** 1.21 + .47 * np.sin(t + phase)
    echo = undertow * t - 11.3 * u - phase + .32 * np.cos(2 * t - u * 4)
    drag = np.clip((u - .64) / .36, 0, 1) ** 2
    reach = np.sin(u * math.pi * .56) ** 2 if upper else np.sin(u * math.pi * .55)
    # The valley rises and falls. Air pushes across the ascending outside
    # edge and turns the free end back over itself.
    dx = (42 if upper else -27) * np.cos(bend + .4) + 12 * np.cos(echo)
    dy = (62 if upper else 55) * np.sin(bend) + 13 * np.sin(echo + .6)
    dx += drag * (41 * np.sin(bend - 1.3) + 17 * np.cos(2 * t + phase))
    dy += drag * 43 * np.sin(bend - 1.5)
    reach *= 1 + .37 * bell(u - .56, .26)
    target = np.stack([sign * dx * reach, dy * reach], axis=2)

    # Fit in the local frame of each chord. Penalize stretch more than
    # rotation, and penalize changes in both between neighbouring chords.
    # This smooths curvature even around the sharp returns at the tips.
    edges = np.diff(path, axis=0)
    count = len(edges)
    frame = np.zeros((count, 2, count + 1, 2))
    for i, (x, y) in enumerate(edges):
        axes = np.array([[x, y], [-y, x]]) / (x * x + y * y)
        frame[i, :, i] = -axes
        frame[i, :, i + 1] = axes
    # Exclude the pinned root. The first component stretches the cloth,
    # the second bends it. The free end can rotate with the previous joint.
    change = frame[:, :, 1:].reshape(count, 2, -1)
    strain = change[:, 0] * 180
    curvature = np.diff(change, axis=0).reshape(-1, count * 2) * 128
    penalty = np.vstack((strain, curvature))
    system = np.eye(count * 2) + penalty.T @ penalty
    goal = target[:, 1:].reshape(len(t), -1)
    delta = np.linalg.solve(system, goal.T).T.reshape(len(t), count, 2)
    pose = np.pad(delta, ((0, 0), (1, 0), (0, 0)))
    # Trim high harmonics to keep the per-particle program compact.
    return np.fft.rfft(pose, axis=0)[:8] / len(t)


def vector(values):
    return "float4(" + ",".join(f"{v:.5f}" for v in values.flat) + ")"


def segment(name, i, path, coeff):
    """Map each rest chord onto two shared moving joints in the native VM.
    In design coordinates y increases down, so negate y for the billboard.
    """
    upper = name.removeprefix("hem").startswith("upper")
    sign = 1 if name.endswith("R") else -1
    hem = name.startswith("hem")
    phase, speed, _, _, delay = CURRENT[name.removeprefix("hem")]
    if hem:
        delay += .19
        phase -= .73
    pair = coeff[:, i:i + 2]
    a, b = path[i:i + 2]
    x, y = b - a
    length = np.hypot(x, y)
    u = (i + .5) / (len(path) - 1)
    terms = [vector(pair[0].real)]
    for n, v in enumerate(pair[1:], 1):
        rate = math.tau * n / LOOP
        terms.extend((f"{vector(2 * v.real)}*cos(t*{rate:.8f})",
                      f"{vector(-2 * v.imag)}*sin(t*{rate:.8f})"))
    motion = "float4 flex = " + "+\n".join(terms) + ";\n"
    # The launch travels along the same chain. A smoothstep opens the fold,
    # then a damped recoil passes through it after the leading edge.
    for suffix, j in (("a", i), ("b", i + 1)):
        at = j / (len(path) - 1)
        start = delay + (.52 if upper else .49) * at
        motion += f"""
float q{suffix} = ObjectState == 2 ? 1.0 : saturate((t-{start:.6f})*1.26);
float r{suffix} = saturate(q{suffix}*1.65);
float open{suffix} = r{suffix}*r{suffix}*(3.0-2.0*r{suffix});
float roll{suffix} = sin(3.14159265*q{suffix});
float fold{suffix} = {at:.6f}*(open{suffix}-1.0+0.32*roll{suffix}*roll{suffix}*sin(6.2831853*q{suffix}-1.1));
"""
    return motion + f"""
float2 launch = float2({sign * 78.0}, {-93.0 if upper else -65.0});
float2 left = flex.xy + launch*folda;
float2 rightEnd = flex.zw + launch*foldb;
float2 chord = float2({x:.6f},{y:.6f}) + rightEnd - left;
float turn = atan2(chord.x*{y:.6f}-chord.y*{x:.6f},chord.x*{x:.6f}+chord.y*{y:.6f});
float stretch = length(chord)/{length:.6f};
float2 drift = (left+rightEnd)*0.5;
float crest = pow({ease(LOOP / speed, phase - math.tau * u)}, 4.0);
float visible = (opena+openb)*0.5;
"""


def silk(rng, name):
    knots = np.asarray(SILK[name])
    s = np.cumsum(np.r_[0., np.hypot(*np.diff(knots[:, :2], axis=0).T)])

    def width(u):
        return np.interp(u, s / s[-1], knots[:, 2])

    cloth = Strands()
    path = knots[:, :2]
    cloth.bundle(rng, path, width, 220, braid=1.35, root=.05, tip=.19, bright=.61, hot=.025)
    # The reflective edge weaves from front to back across the silk.
    p, _ = spline(path)
    u = np.linspace(0, 1, len(p))
    dx, dy = np.gradient(p, axis=0).T
    normal = np.stack([-dy, dx], axis=1) / np.hypot(dx, dy)[:, None]
    edge = np.cos(u * 10.5 + (.35 if name.endswith("R") else -.35))
    for lane, strength in ((.83, .74), (-.94, .27)):
        ridge = p + normal * (lane * width(u) * edge)[:, None]
        cloth.bundle(rng, ridge[::16], lambda t: 1 + .26 * width(t), 38,
                     braid=2.2, root=.08, tip=.15, bright=1.1 * strength, hot=.36)
    yield from wave_masks(name, cloth)


def hem_coefficients(name, coeff):
    """The loose hem follows the same wind a fraction of a second later.
    Sample the main curve along the portion covered by the second sheet.
    """
    n = len(joints("hem" + name))
    along = np.linspace(.36 if name.startswith("upper") else .2, .94, n)
    k = along * (coeff.shape[1] - 1)
    i = k.astype(int)
    lag = .16 + .24 * along
    delta = coeff[:, i] + (coeff[:, i + 1] - coeff[:, i]) * (k - i)[None, :, None]
    phase = np.arange(len(coeff))[:, None] * math.tau * lag / LOOP
    return .83 * delta * np.exp(-1j * phase[:, :, None])


def wave_masks(name, cloth):
    for key, card, pos, count in stations(name):
        def window(t):
            return .5 + .5 * np.cos(np.pi * np.clip((abs(t - pos) * count - .17) / .66, 0, 1))

        body = cloth.draw(card, window)
        yield key, sheen(body, .83) + .12 * eclipse.soften(body, 11)


def sparks(rng, card, positions):
    """Pinpoints, a few diffraction stars and soft skirts, at subpixel coordinates."""
    x, y = grid(card)
    image = np.zeros_like(x)
    for px, py, size in positions:
        ix = int((px - (card[2] if len(card) == 3 else CX)) * N / (2 * card[1]) + N / 2)
        iy = int((py - card[0]) * N / (2 * card[1]) + N / 2)
        if not (0 <= ix < N and 0 <= iy < N):
            continue
        region = np.s_[max(0, iy - 24):iy + 25, max(0, ix - 24):ix + 25]
        dx, dy = x[region] - px, y[region] - py
        r = np.hypot(dx, dy)
        point = bell(r, size) + .12 * bell(r, size * 3.4)
        if size > 2.63:
            point += .48 * (bell(dx, 1) + bell(dy, 1)) * bell(r, size * 4)
        image[region] += point * rng.uniform(.6, 1.4)
    return np.clip(image, 0, 1)


def artwork():
    rng = np.random.default_rng(3541)
    x, y = grid(INNER)
    outside = door(x, y)
    inside = np.clip((12 - outside) / 21, 0, 1)
    yield "hollow", np.clip(.5 - (outside - 8) / 14, 0, 1)
    # Feathered, diagonal curtains of gas, with a dark channel through the centre.
    warp = fbm(rng, 5, 4)
    for k in range(3):
        cloud = fbm(rng, 6, 5)
        lean = (x - CX) * .65 + y + 31 * warp + 17 * cloud
        filament = bell(np.sin(lean / 39 + k * 2.1), .24)
        smoke = np.clip(.52 + .48 * cloud, 0, 1) ** 3
        yield f"depths{k}", inside * smoke * (.18 + .83 * filament) * (.3 + .7 * bell(y - 781, 117))
    yield "stars", inside * sparks(rng, INNER, [(rng.uniform(450, 798), rng.uniform(284, 840),
                                                rng.uniform(.45, 1.6)) for _ in range(470)])
    vx, vy = grid(VORTEX)
    r = np.hypot(vx - CX, (vy - 771) * 2.2) / 170
    a = np.arctan2((vy - 771) * 2.2, vx - CX)
    churn = fbm(rng, 6, 6)
    arms = bell(np.sin(2 * a + 9 * r + churn * 1.8), .55)
    yield "vortex", arms * np.clip(.52 + .55 * churn, 0, 1) * bell(r, .76) * np.clip((1 - r) * 5, 0, 1)

    fire = arch(rng)
    base = fire.draw(SCENE)
    yield "frame", sheen(base, .72)
    for k in range(FLOW):
        def band(s):
            return bell(((s - k / FLOW) % 1) - .5, .17)
        yield f"flow{k}", sheen(fire.draw(SCENE, band), .66)
    sx, sy = grid(SCENE)
    roots = sum(bell(np.hypot((sx - rx) / 2.6, sy - 838), 28) for rx in (448, 800))
    yield "aura", 1 - np.exp(-.81 * eclipse.soften(base, 23) - roots)
    yield "arcs0", halo(CROWN, RING_BACK)
    yield "arcs1", halo(LIP, RING_FRONT)
    for i, (facets, card) in enumerate(((CROWN, RING_BACK), (LIP, RING_FRONT))):
        # Broken specular track. Phases are distances along the visible sweep.
        for k in range(3):
            group = Strands()
            for j, (width, *path) in enumerate(facets):
                trace(group, path, width * .45, 1)
                for index in range(-4, 0):
                    group.along[index] = (j + group.along[index]) / len(facets)
            yield f"flash{i}{k}", sheen(group.draw(card, lambda u: bell((u - k / 3 + .5) % 1 - .5, .11)), 3)

    dust = []
    for name, knots in SILK.items():
        yield from silk(rng, name)
        gold = Strands()
        for curve in FILIGREE[name]:
            trace(gold, curve, 1.05, 1.25)
        hem = Strands()
        hem.bundle(rng, HEMS[name], taper(31, 2, .2), 55, braid=1.3, bright=.58, hot=.09, tip=.29)
        yield from wave_masks("hem" + name, hem)
        path, _ = spline([k[:2] for k in knots])
        gold.bundle(rng, path[::20], taper(72, 12, 1), 12, braid=1.55, hot=.32, bright=.82)
        yield "gold" + name, sheen(gold.draw(SCENE), 1.12)
        dust.extend([(*p, rng.uniform(.62, 1.93)) for p in path[rng.integers(len(path), size=130)]
                     + rng.normal(0, 42, (130, 2))])
    dust += [(rng.choice([rng.uniform(293, 445), rng.uniform(804, 953)]), rng.uniform(172, 863), rng.uniform(.65, 2.75)) for _ in range(120)]
    yield "motes", sparks(rng, SCENE, dust) * np.clip((640 - abs(sx - CX)) / 30, 0, 1)
    # A fan of tapered, beaded trails for the outward impulse.
    jet = Strands()
    heads = []
    for _ in range(26):
        x0, y0 = rng.uniform(-110, 70), rng.uniform(-114, 114)
        end = x0 + rng.uniform(25, 114), y0 * 1.47
        trace(jet, [(x0, y0), (x0 + 21, y0 * 1.27), end], rng.uniform(.4, 1.6), rng.uniform(.16, 1))
        heads.append((*end, rng.uniform(.65, 2.6)))
    yield "stream", sheen(jet.draw((0, 240, 0)), 1.14) + sparks(rng, (0, 240, 0), heads)

    pool = np.zeros_like(sx)
    stone = np.clip(.48 + .51 * fbm(rng, 6, 32), 0, 1)
    for rx, gain in ((448, 1.), (800, 1.), (CX, .15)):
        d = sy - GROUND
        pool += gain * bell(np.hypot((sx - rx) / 3.0, d), 16)
        pool += gain * .85 * bell(sx - rx, 43) * np.clip(d / 14, 0, 1) * np.exp(-np.maximum(d, 0) / 84) * stone ** 2
    yield "pool", np.clip(pool, 0, 1)


def masks():
    # The material samples the BC4 red channel as radiance. Shape the falloff
    # before the shared writer's square root so thin curls keep a clean edge.
    for name, mask in artwork():
        power = 1.63 if name.startswith(("upper", "lower", "hem", "frame", "flow", "gold")) else 1.55
        if name.startswith(("depths", "hollow", "vortex")):
            power = 1
        yield name, np.clip(mask, 0, 1) ** power


def wave(period, phase=0.0):
    return f"sin(t*{2 * math.pi / period:.6f}+{phase:.4f})"


def ease(period, phase=0.0):
    """0..1 and back, smoothly (a raised cosine)."""
    return f"(0.5-0.5*cos(t*{2 * math.pi / period:.6f}+{phase:.4f}))"


def layers():
    # Mask, radiance, design card, gain, rotation, travel x/y (up), scale and local script.
    def card(name, rgb, rect, gain="1.0", angle="0.0", dx="0.0", dy="0.0", size="1.0", script=""):
        return name, rgb, rect, gain, angle, dx, dy, size, script

    yield card("hollow", (.018, .016, .048), INNER, ".99")
    for k in range(3):
        ph = -2 * math.pi * k / 3
        yield card(f"depths{k}", (.46, .43, .81), INNER, f".24+.62*{ease(6, ph)}",
                   dx=f"6.0*{wave(6, ph)}", dy=f"-12.0*{wave(6, ph)}")
    for k in range(2):
        life = f"frac(t/6.0+{.5 * k})"
        yield card("stars", (.35, .32, .63), INNER, f".81*pow(sin(3.14159265*{life}),2.0)",
                   dx=f"{9 - 18 * k}.0*{life}", dy=f"37.0*{life}")
    yield card("vortex", (.48, .44, .8), VORTEX, f".51+.1*{wave(4)}", f".12*{wave(6)}",
               dx=f"9.0*{wave(4)}", size=f"1.0+.07*{wave(3)}")
    yield card("aura", (.46, .29, .145), SCENE, f".6+.05*{wave(6)}")
    yield card("frame", (1.24, 1.01, .77), SCENE, size=f"1.0+.005*{wave(6)}")
    for k in range(FLOW):
        yield card(f"flow{k}", (1.23, 1.03, .78), SCENE,
                   f".72*pow({ease(3, -2 * math.pi * k / FLOW)}, 3.0)", f".009*{wave(4, k)}")

    for name in SILK:
        upper = name.startswith("upper")
        sign = 1 if name.endswith("R") else -1
        lag = CURRENT[name][0]
        path = joints(name)
        coeff = current(name, path)
        for i, (key, rect, _, _) in enumerate(stations(name)):
            yield card(key, (1.33, 1.22, 1.19), rect,
                       "visible*(.86+.84*crest+1.28*rolla*rolla)",
                       "turn", "drift.x", "-drift.y", "stretch", segment(name, i, path, coeff))
        hem = "hem" + name
        trailing = hem_coefficients(name, coeff)
        hem_path = joints(hem)
        for i, (key, rect, _, _) in enumerate(stations(hem)):
            yield card(key, (1.29, .91, .55), rect, "visible*(.9+.58*crest+.69*rolla*rolla)",
                       "turn", "drift.x", "-drift.y", "stretch", segment(hem, i, hem_path, trailing))
        yield card("gold" + name, (.91, .64, .39), SCENE, f"wing*(.85+.27*{wave(3, lag)})",
                   f"{sign * .037}*{wave(4, lag - 5.4)}", dy=f"11.0*{wave(3, lag)}",
                   size=f".79+.21*wing+.022*{wave(6, lag)}")
        for i in range(2):
            # Delayed spray along each flight, with longer and shorter curved wakes.
            delay = .18 + .15 * i + (.035 if sign < 0 else 0) + (.07 if not upper else 0)
            motion = f"""
float q = ObjectState == 2 ? 1.0 : saturate((t-{delay:.5f})*{1.09 + .25 * i:.4f});
float flight = q*(2.0-q);
float burst = sin(3.14159265*q);
"""
            yield card("stream", (1.72, 1.18, .6), (535 if upper else 804, 240),
                       f"{1.14 - .39 * i}*burst*burst", f"{0.0 if sign > 0 else math.pi}+{sign}.0*(flight-{.29 + .54 * i + (0 if upper else .22)})",
                       f"{sign}.0*(94.0+{441 - 62*i}.0*flight)",
                       f"{367 if upper else 249}.0*flight+{71 - 103*i}.0*burst", ".45+.64*flight", motion)

    for i, rect in enumerate((RING_BACK, RING_FRONT)):
        angle = f"{.014 if i else -.019}*{wave(12, i * 2)}+{.19 if i else -.27}*(1.0-halo)"
        size = f".73+.27*halo+.009*{wave(6, i * 2)}"
        dy = f"6.0*{wave(6, i * 2)}"
        script = f"""
float h = ObjectState == 2 ? 1.0 : saturate((t-{.15 + .1 * i})*1.71);
float halo = h*h*(3.0-2.0*h);
"""
        yield card(f"arcs{i}", (1.34, .98, .59), rect, "halo", angle, dy=dy, size=size, script=script)
        for k in range(3):
            pulse = ease(6, i - 2 * math.pi * k / 3)
            yield card(f"flash{i}{k}", (1.38, 1.21, .93), rect, f"halo*pow({pulse}, 3.0)",
                       angle, dy=dy, size=size, script=script)
    for period, phase in ((4, .0), (6, .53), (3, .25)):
        life = f"frac(t/{period:.1f}+{phase})"
        yield card("motes", (.82, .56, .32), SCENE, f"wing*1.27*pow(sin(3.14159265*{life}),2.0)",
                   f".14*{wave(period, phase * 11)}", dx=f"27.0*{wave(period, phase * 13)}",
                   dy=f"127.0*{life}-49.0", size=f"{1.0 - phase * .29}+.14*{life}")
    yield card("pool", (1.53, 1.12, .57), SCENE, f".95+.15*{wave(3)}")


def evolve(kind, spec):
    name, (red, green, blue), rect, gain, rotation, dx, dy, size, motion = spec
    near = TOWARD.get("arcs" + name[5] if name.startswith("flash") else name, BASE_TOWARD)
    x = rect[2] - CX if len(rect) == 3 else 0
    # Construct screen right from the forward and up axes. This also avoids
    # the opposite view.axisSide convention in the offline camera.
    # _B's zero term keeps `local` in its register until after the transform. The compiler otherwise puts the result in
    # the same one, and D2R's transform run in place moves every particle of a page but the first by its position again:
    # with two Wakes in view only one was drawn.
    return f"""#kind {kind}
{eclipse.EXTERNS}
float t = effect.age();
float close = min(1.0, self._5 + ((ObjectState >= 3 || !effect.isRunning()) ? effect.dt * 2.42 : 0.0));
self._5 = close;
float rise = ObjectState == 2 ? 1.0 : saturate(t * 1.78);
float opening = rise*rise*(3.0-2.0*rise);
float w = ObjectState == 2 ? 1.0 : saturate((t-0.32)*1.52);
float wing = w*w*(3.0-2.0*w);
float scale = {eclipse.PORTAL_SCALE}*(0.055+0.945*opening)*(1.0-close*close);
{motion}
float3 local = self._4;
float3 right = cross(view.axisForward(0), view.axisUp(0));
float3 offset = right*({x:.6f}+({dx}))*{S} + view.axisUp(0)*({height(rect):.6f}+({dy})*{S});
self._9 = xform_l2w_f_masked(local, 17) + (offset - view.axisForward(0)*{near})*scale;
self._A = {rect[1]*S:.6f}*({size})*scale;
self._B = {rotation}+0.0*local.x;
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
    assert all(v["filename"] != path for v in variants), "retained portal path already in use"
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
        eclipse.write_masks(DATA, MASK, masks)
        # Retire the five full-width wing masks replaced by the spline sections.
        for name in ("gauzeL", "gauzeR", "threadsL", "threadsR", "gold"):
            (DATA / MASK.removeprefix("data/") / (name + ".texture")).unlink(missing_ok=True)
        OUTPUT.write_bytes(data)
        for path, text in zip(DEFINITIONS, bound):
            path.write_bytes(text)

"""Build the Archangel's Wake portal (#3541) with the pinned AssetKit. Run from the repository root.

White-gold wing sweeps frame a violet arch. The effect reuses the Angelic Portal's billboard builder
(solar_eclipse.py) with its own masks, layers and scripts, and appends variant 4 to both portal definitions."""
import argparse
import json

import numpy as np

import solar_eclipse as eclipse

ROOT = eclipse.ROOT
DATA = eclipse.DATA
OUTPUT = eclipse.PORTALS / "vfx_archangels_wake.particles"
DEFINITIONS = (eclipse.DEFINITION, eclipse.DEFINITION.with_name("portal_permanent.json"))
MASK = "data/hd/vfx/textures/archangels_wake/"
VARIANT = 4
N = 512
# World half extents of each mask's billboard. The arch is 4.7 wide and 7.6 tall, its sill on the ground.
NEAR, FAR = 5.0, 8.6
HALF_WIDTH, SPRING, SILL = 2.35, 1.7, -3.55
HALO, STARS, WINGS, POOL = .85, .3, 1.8, SILL - .1  # billboard centres above the effect origin


def grid(extent, cy=0.0):
    y, x = (np.indices((N, N), dtype=float) + .5) * (2 / N) - 1
    return x * extent, -y * extent + cy


def bell(d, width):
    return np.exp(-(d / width) ** 2)


def arch(x, y, inset=0.0):
    """Signed distance outside the arch (negative inside)."""
    # Below the spring line hypot() is |x|: straight sides under a round head.
    return np.maximum(np.hypot(x, np.maximum(y - SPRING, 0)) - (HALF_WIDTH - inset), SILL + inset - y)


def splat(image, extent, cy, xs, ys, weight):
    """Subpixel line coverage, as solar_eclipse.prominence draws its filaments."""
    px = (xs / extent + 1) * (N / 2) - .5
    py = (1 - (ys - cy) / extent) * (N / 2) - .5
    for dx, dy in ((0, 0), (0, 1), (1, 0), (1, 1)):
        xx, yy = np.floor(px).astype(int) + dx, np.floor(py).astype(int) + dy
        valid = (xx >= 0) & (xx < N) & (yy >= 0) & (yy < N)
        energy = (1 - abs(xx - px)) * (1 - abs(yy - py)) * weight
        np.add.at(image, (yy[valid], xx[valid]), energy[valid])


def edge(h):
    """The arch's outer edge on the right at height h."""
    return np.sqrt(np.maximum(HALF_WIDTH**2 - np.maximum(h - SPRING, 0)**2, 0))


# Each feather leaves the arch at a height, heading (radians from outward), length, bend and the curl of its tip.
FEATHERS = ((-3.0, -.55, 3.8, 1.3, -2.6), (-1.6, -.25, 5.3, 1.5, -2.2), (-.1, .05, 6.2, 1.25, 2.6),
            (1.4, .35, 5.5, 1.05, 2.9), (2.8, .8, 4.0, .7, 3.2), (3.8, 1.25, 2.5, .35, 2.4))


def wings(rng, cy):
    """Both wings: each feather is a translucent sheet of fine strands that sweeps out and up and curls at its tip."""
    glow = np.zeros((N, N))
    t = np.linspace(0, 1, 1600)
    for side in (-1, 1):
        for h, heading, length, bend, curl in FEATHERS:
            # Integrate a heading that turns upward along the feather and hooks at the tip.
            theta = heading + bend * t + curl * np.clip((t - .72) / .28, 0, 1) ** 2
            step = length / len(t)
            path = np.cumsum(np.stack([np.cos(theta), np.sin(theta)], 1) * step, 0) + [edge(h) - .1, h]
            normal = np.stack([-np.sin(theta), np.cos(theta)], 1)
            width = (.08 + .55 * np.sin(np.pi * np.clip(t * 1.15, 0, 1)) ** .7) * (1 - .6 * t)
            for strand in range(26):
                lane = rng.uniform(-1, 1)
                wave = rng.uniform(0, 6.28)
                off = (lane * width + .08 * np.sin(t * (6 + strand % 7) + wave) * t)[:, None] * normal
                p = path + off
                fade = np.clip(1.15 - 1.05 * t + .25 * np.sin(t * 8 + wave), 0, 1) * np.clip(t * 12, 0, 1)
                fade *= (1 - .7 * abs(lane)) * (1.5 if strand < 3 else .32)
                splat(glow, FAR, cy, side * p[:, 0], p[:, 1], fade)
    glow = .35 * glow + .30 * eclipse.soften(glow, 3) + .22 * eclipse.soften(glow, 9) + .10 * eclipse.soften(glow, 26)
    return 1 - np.exp(-1.1 * glow)  # soft saturation keeps the overlapping sheets translucent


def masks():
    rng = np.random.default_rng(3541)
    x, y = grid(NEAR)
    outside = arch(x, y)
    yield "hollow", np.clip(.4 - outside * 4, 0, 1)
    # Deep violet cloud inside the arch; two variants cross-fade in game.
    for i in range(2):
        swirl = np.arctan2(y - .3, x) + .45 * np.hypot(x, y - .3)
        cloud = sum(np.sin(swirl * (3 + j*2 + i) + rng.random() * 6.28 + y * (.7 + .4*j)) * .62**j for j in range(6))
        cloud += .6 * sum(np.sin(x * (1.3 + j) + y * (2.1 - .3*j) + rng.random() * 6.28) * .55**j for j in range(4))
        depth = np.clip(-outside / 1.4, 0, 1)
        yield f"depths{i}", np.clip(.42 + .23 * cloud, 0, 1) * depth * (.55 + .45 * bell(x, 1.6))
    # Stars inside a circle that rotates within the arch.
    sx_, sy_ = grid(NEAR, STARS)
    rr = np.hypot(sx_, sy_ - STARS)
    stars = np.zeros_like(x)
    for _ in range(95):
        sx, sy = rng.uniform(-1.95, 1.95, 2)
        if np.hypot(sx, sy) > 1.95:
            continue
        stars += bell(np.hypot(sx_ - sx, sy_ - STARS - sy), rng.uniform(.018, .05)) * rng.uniform(.3, 1)
    yield "stars", stars * np.clip((2.05 - rr) * 3, 0, 1)
    # The lit rim: a hot inner line, a white-gold body and a wide bloom.
    d = outside + .02
    yield "rim", bell(d, .045) + .45 * bell(d, .16) + .12 * bell(d, .55)
    # The broken halo around the head of the arch.
    hx, hy = grid(NEAR, HALO)
    hr, ha = np.hypot(hx, hy - HALO), np.arctan2(hy - HALO, hx)
    gaps = np.clip(np.sin(ha * 7 + .8) * 3 + 1.4, 0, 1) * np.clip(np.sin(ha * 3 + 2.2) * 4 + 2.6, 0, 1)
    yield "halo", (bell(hr - 3.6, .035) + .25 * bell(hr - 3.6, .14)) * gaps
    # Both wings, two strand draws cross-faded for a shimmer.
    for i in range(2):
        yield f"wings{i}", wings(rng, WINGS)
    wx, wy = grid(FAR, WINGS)
    motes = np.zeros_like(wx)
    for _ in range(140):
        sx, sy = rng.uniform(-7.5, 7.5), rng.uniform(-3, 7.5)
        if abs(sx) < 2.6 and sy < 4.3:
            continue
        motes += bell(np.hypot(wx - sx, wy - sy), rng.uniform(.05, .11)) * rng.uniform(.2, 1)
    yield "motes", motes
    # Gold light on the ground beneath the sill, violet at its heart. Flattened by the camera's view of the floor.
    gx, gy = grid(NEAR)
    gr = np.hypot(gx / 1.0, gy * 3.2)
    yield "pool", (.75 * bell(gr, 1.3) + .25 * bell(gr, 3.2)) * np.clip((4.6 - gr) * 2, 0, 1)


def layers():
    # mask, RGB radiance, half extent, rotation, gain, centre height; the hollow alone is alpha blended
    yield "hollow", (.035, .018, .075), f"{NEAR}", "0.0", "0.94", 0.0
    yield "depths0", (.36, .21, .88), f"{NEAR}", "0.0", "0.62+0.3*sin(t*0.9)", 0.0
    yield "depths1", (.27, .16, .74), f"{NEAR}", "0.0", "0.62-0.3*sin(t*0.9)", 0.0
    yield "stars", (.78, .72, 1.35), f"{NEAR}", "0.05*t", "0.85+0.3*sin(t*2.3)", STARS
    yield "rim", (2.6, 2.15, 1.5), f"{NEAR}", "0.0", "1.0+0.12*sin(t*3.1)", 0.0
    yield "halo", (2.0, 1.45, .6), f"{NEAR}", "0.11*t", "0.85+0.15*sin(t*1.9)", HALO
    yield "halo", (1.4, 1.0, .45), f"{NEAR}*1.06", "-0.07*t", "0.45", HALO
    yield "wings0", (1.1, 1.06, .98), f"{FAR}*(1.0+0.015*sin(t*1.3))", "0.0", "0.8+0.2*sin(t*1.7)", WINGS
    yield "wings1", (.95, .68, .3), f"{FAR}*(1.0+0.015*cos(t*1.3))", "0.0", "0.8-0.2*sin(t*1.7)", WINGS
    yield "motes", (2.4, 1.8, .9), f"{FAR}", "0.03*sin(t*0.7)", "0.45+0.2*sin(t*4.1)", WINGS
    yield "pool", (1.6, 1.15, .55), f"{NEAR}", "0.0", "0.9+0.1*sin(t*2.2)", POOL


def evolve(kind, spec):
    _, (red, green, blue), size, rotation, gain, height = spec
    if spec[0].startswith(("wings", "motes")):
        gain = f"({gain})*saturate((opening-0.25)*1.8)"  # the wings unfurl once the arch has opened
    return f"""#kind {kind}
{eclipse.EXTERNS}
float t = effect.age();
float close = min(1.0, self._5 + ((ObjectState >= 3 || !effect.isRunning()) ? effect.dt * 2.42 : 0.0));
self._5 = close;
float rise = ObjectState == 2 ? 1.0 : saturate(t * 1.78);
float opening = rise*rise*(3.0-2.0*rise);
float scale = {eclipse.PORTAL_SCALE}*(0.055+0.945*opening)*(1.0-close*close);
self._9 = xform_l2w_f_masked(self._4, 17) + view.axisUp(0)*({height})*scale;
self._A = ({size})*scale;
self._B = {rotation};
self._C = float4({red}, {green}, {blue}, 1.0);
self._D = ({gain})*(1.0-saturate((close-0.86)*7.15));
self._E = effect.isRenderingEnabled();
self.kill(close >= 1.0);
"""


def depth(name):
    # The hollow sorts behind its own glow; the ground pool behind everything.
    return {"pool": -1.0, "hollow": -.6, "depths0": -.3, "depths1": -.3}.get(name, 0.0)


def particles():
    return eclipse.particles(list(layers()), evolve, MASK, "Wake", ("hollow",), depth, (.82, .62, 1.0))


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
        eclipse.write_masks(DATA, MASK, masks)
        OUTPUT.write_bytes(data)
        for path, text in zip(DEFINITIONS, bound):
            path.write_bytes(text)

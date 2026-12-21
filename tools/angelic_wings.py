"""Build the original Angelic Wings effect from the installed Chronicle backlight graph with AssetKit (#3539).

Only the graph's plumbing is reused: one billboard layer, its emitter and its texture. Every other renderer is off. New
spawn and evolve scripts place each particle on one of two swept wings (a leading edge and nine hanging feathers).

An overlay draws at the unit's feet at world yaw 0, whatever the unit faces, and attaching it to a bone gave a broken
frame in game (#3539 movement check: every point fell to the feet and the streaks crossed the screen). So the effect
works out the facing itself, as the stock sparks work out their speed: each frame a particle compares the effect's
position (xform mask 17, translation only, as stock) with the last one it saw. While the unit moves, that direction
is the facing (a walking unit faces where it goes) and the wings go behind it (local -z, the player skeletons face +z).
A still unit keeps the last facing each particle saw. The particles never die, and none is added after the first
1.5 s, so a long rest loses nothing; a teleport carries them along. A particle that has not yet seen a step stays
invisible, so the wings show from the first step and stay, without guessing a facing.
"""

import hashlib
from pathlib import Path

SOURCE = "data/hd/vfx/particles/overlays/common/chronicle/vfx_chronicle_backlight.particles"
TARGET = "data/hd/vfx/particles/overlays/common/angelic_wings/vfx_angelic_wings.particles"

# Stock SHA-256 -> reviewed Angelic Wings SHA-256. Keep each source paired with its own verified output.
OUTPUTS = {
    # 3.3.93847: the same graph; each script pair lists its kinds in the other order, and both get the same body
    "1da66e780251884d2280e14b246f7a89df2879ba4a6483964dbf1aadc7bf3d64":
        "18485a9ca189454b54809392bac58d6b595ef8c7b2e26b14de8162d21c305310",
    # 3.4.95032
    "8f79dca13d0a8c8bad2065a57ec8b0a4d9561f2936eb752b05df9a77ba25891a":
        "cfbba00a0f93c9b6e6f1c096e9cf106e0026d05041ba1d9ca109c465fb6c6913",
}

LAYER = "Sparks Static"
RENDERER = 7  # that layer's billboard
EMITTER = (616, 617)  # the EventMultiplier evolve pair that feeds the layer through its EventDelay
SPAWN, EVOLVE = 753, (754, 755)
RATE = "effect.dt * (effect.age() < 1.5 ? 180.0 : 0.0)"  # about 270 in the first 1.5 s, and no more: none dies
WHITE_GOLD = (2.2, 1.85, 1.15, 1.0)

# Local units: the player skeletons stand about 6.3 to the neck and face +z. Height is the graph's own attribute (5.36).
# 30% of the particles draw the leading edge, the rest nine feathers that lengthen and fan out towards the tip.
SPAWN_SOURCE = """
float side = rand(0.0, 1.0) < 0.5 ? -1.0 : 1.0;
float pick = rand(0.0, 1.0);
float k = floor(rand(0.0, 9.0));
float u = pick < 0.3 ? rand(0.0, 1.0) : (k + 0.5) / 9.0;
float s = pick < 0.3 ? 0.0 : sqrt(rand(0.0, 1.0));
float arch = 1.0 - (1.0 - u) * (1.0 - u);
float3 lead = float3(side * (0.18 + 1.55 * u), Height + 1.5 * arch, -0.4 - 0.5 * u);
float a = 0.08 + 0.7 * u;
float3 dir = float3(side * sin(a), -cos(a), -0.18);
self._C = lead + dir * float3((0.9 + 1.1 * u) * s);
self._B = pick < 0.3 ? float3(side, 0.75, -0.2) : dir;
self._D = float3(s, pick < 0.3 ? 1.0 : 0.0, u);
self.invLife = 0.0;
self._9 = rand(0.75, 1.0);
self._A = rand(0.0, 6.283185);
self._6 = float3(0.0);
self._7 = 0.0;
self._8 = xform_l2w_f_masked(float3(0.0), 17);
"""

# The stock camera-distance scale stays. _6 is the facing this particle last saw (zero: none yet), _8 the effect's
# position a frame ago. Position, streak axis (along the feather), width and alpha follow from the local point.
SEEN_FACE = "float3 face = moving ? float3(step.x / run, 0.0, step.z / run) : self._6;\n"
EVOLVE_SOURCE = """
float3 t0 = view.position(0) - effect.position();
float t1 = saturate(sqrt(dot(t0, t0)) * 0.33333334 + -294.0);
float t2 = min(t1 * t1 * (3.0 - t1 * 2.0), 1.0) * 0.5 + 1.0;
float3 here = xform_l2w_f_masked(float3(0.0), 17);
float3 step = here - self._8;
self._8 = here;
float run = sqrt(step.x * step.x + step.z * step.z);
bool moving = effect.dt > 0.0 && run > effect.dt * 1.0 && run < 3.0;
float3 face = moving ? float3(step.x / run, 0.0, step.z / run) : self._6;
self._6 = face;
float3 side = float3(face.z, 0.0, -face.x);
float shimmer = sin(effect.age() * 5.0 + self._A);
float3 p = self._C + float3(0.0, 0.05 * shimmer, 0.0);
float3 w = here + side * float3(p.x) + float3(0.0, p.y, 0.0) + face * float3(p.z);
float3 b = side * float3(self._B.x) + float3(0.0, self._B.y, 0.0) + face * float3(self._B.z);
float edge = self._D.y;
float seen = dot(face, face) > 0.5 ? 1.0 : 0.0;
self._E = w;
self._F = (0.05 + edge * 0.03) * (1.0 - self._D.x * 0.55) * t2 * self._9 * seen;
self._10 = b * float3((0.22 + edge * 0.1) * t2);
self._11 = (0.8 + 0.2 * shimmer) * (0.75 + edge * 0.25) * seen;
self._12 = effect.isRenderingEnabled();
"""


def generate(b: bytes) -> bytes:
    source = hashlib.sha256(b).hexdigest()
    if source not in OUTPUTS:
        raise ValueError(f"Unreviewed Chronicle backlight {SOURCE} (SHA-256 {source})")
    wings = _wings(b)
    if hashlib.sha256(wings).hexdigest() != OUTPUTS[source]:
        raise ValueError(f"Unexpected Angelic Wings output for Chronicle SHA-256 {source}")
    return wings


def _header(src: str) -> str:
    # The decompiled pragmas and externals; compile(base=) keeps the stock table, so new bodies bind the same streams.
    return "\n".join(line for line in src.splitlines() if line.startswith(("//", "#", "extern")))


def _wings(b: bytes, face: str | None = None) -> bytes:
    import struct

    from assetkit.fx import cbvm, graph, lang
    from assetkit.formats.hd_particles import ParticleFile

    count = sum(len(layer.renderers) for layer in graph.load(b).layers)
    ops = [
        dict(op="enable", renderer=[i for i in range(count) if i != RENDERER], on=False),
        dict(op="prop", renderer=RENDERER, name="GradientRemap", value=False),
    ]
    pf = graph.PFile.read(graph.apply_edits(b, ops))
    for layer in graph.load(pf.data()).layers:
        if layer.name != LAYER:
            continue
        for field in layer.fields:
            if any(i.endswith(":Color.Color") for i in field.inputs):
                # Give the colour its own default: the stock one shares its slot with the blend contribution.
                lo = pf.obj(layer.obj)
                tab = lo.get(0)
                pf.obj(field.obj).set(4, struct.pack("<I", len(tab) // 32))
                lo.set(0, tab + struct.pack("<4f", *WHITE_GOLD) + bytes(16), 16)
    file = ParticleFile(pf.data())
    updates = []
    for sc in cbvm.scripts(file):
        n = sc.obj + 1
        src = lang.decompile(sc)
        if n in EMITTER:
            new = src.replace("effect.dt * 6.0", RATE)
            if new == src:
                raise ValueError(f"Unexpected Chronicle emitter script {n}")
        elif n == SPAWN:
            new = _header(src) + SPAWN_SOURCE
        elif n in EVOLVE:
            new = _header(src) + (EVOLVE_SOURCE if face is None else EVOLVE_SOURCE.replace(SEEN_FACE, f"float3 face = {face};\n"))
        else:
            continue
        result = lang.compile(new, base=sc)
        result.obj = sc.obj
        updates.append(result)
    if len(updates) != 5:
        raise ValueError("Unexpected Chronicle backlight script count")
    return cbvm.write_scripts(file, updates)


def build(storage, data: Path) -> None:
    wings = generate(storage.read("data:" + SOURCE))
    target = data / TARGET.removeprefix("data/")
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(wings)
    if target.read_bytes() != wings:
        raise OSError("Could not verify Angelic Wings particle output")


# The tile preview only: AssetKit cannot walk an overlay, so this copy faces away from the game camera (azimuth 45) and
# shows both wings spread towards the viewer. It is rendered from the cache, never installed.
PREVIEW_FACE = "float3(-0.70710677, 0.0, -0.70710677)"


def preview(storage, data: Path) -> None:
    b = storage.read("data:" + SOURCE)
    generate(b)  # a reviewed source only
    target = data / TARGET.removeprefix("data/")
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(_wings(b, PREVIEW_FACE))

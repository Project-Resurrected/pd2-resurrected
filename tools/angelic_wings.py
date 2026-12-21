"""Build the original Angelic Wings effect from the installed Chronicle backlight graph with AssetKit (#3539).

Only the graph's plumbing is reused: one billboard layer, its emitter and its texture. Every other renderer is off. New
spawn and evolve scripts place each particle on one of two swept wings (a leading edge and nine hanging feathers). Each
frame the scripts carry it through the effect's translation and rotation (xform mask 19, not the stock 17, which is
translation only), so the wings stay on the upper back (local -z: the player skeletons face +z) and turn with the
facing of whatever frame the overlay entity is attached to.
"""

import hashlib
from pathlib import Path

SOURCE = "data/hd/vfx/particles/overlays/common/chronicle/vfx_chronicle_backlight.particles"
TARGET = "data/hd/vfx/particles/overlays/common/angelic_wings/vfx_angelic_wings.particles"

# Stock SHA-256 -> reviewed Angelic Wings SHA-256. Keep each source paired with its own verified output.
OUTPUTS = {
    # 3.4.95032
    "8f79dca13d0a8c8bad2065a57ec8b0a4d9561f2936eb752b05df9a77ba25891a":
        "2d03c29a86a41ffde5b416cf15e79b69ed4fffba4c748e13ff78534e1cff1719",
}

LAYER = "Sparks Static"
RENDERER = 7  # that layer's billboard
EMITTER = (616, 617)  # the EventMultiplier evolve pair that feeds the layer through its EventDelay
SPAWN, EVOLVE = 753, (754, 755)
RATE = "effect.dt * 220.0"  # about 260 particles alive at their 0.9-1.5 s lives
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
self.invLife = rcp(rand(0.9, 1.5));
self._9 = rand(0.75, 1.0);
self._A = rand(0.0, 6.283185);
self._6 = 0.0;
self._7 = 0.0;
self._8 = float3(0.0);
"""

# The stock camera-distance scale stays. Position, streak axis (along the feather), width and alpha are recomputed
# every frame from the local point. Unlike the stock sparks they keep drawing while the unit moves.
EVOLVE_SOURCE = """
float3 t0 = view.position(0) - effect.position();
float t1 = saturate(sqrt(dot(t0, t0)) * 0.33333334 + -294.0);
float t2 = min(t1 * t1 * (3.0 - t1 * 2.0), 1.0) * 0.5 + 1.0;
float3 p = self._C + float3(0.0, 0.05 * sin(self.lifeRatio * 6.283185 + self._A), 0.0);
float3 w = xform_l2w_f_masked(p, 19);
float edge = self._D.y;
self._E = w;
self._F = (0.05 + edge * 0.03) * (1.0 - self._D.x * 0.55) * t2 * self._9;
self._10 = (xform_l2w_f_masked(p + self._B, 19) - w) * float3((0.22 + edge * 0.1) * t2);
self._11 = sampler0.sample(self.lifeRatio) * (0.75 + edge * 0.25);
self._12 = effect.isRenderingEnabled();
self.kill(_pksi_vvHasTeleported_SI());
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


def _wings(b: bytes) -> bytes:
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
            new = _header(src) + EVOLVE_SOURCE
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

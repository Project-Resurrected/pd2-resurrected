"""Build the original Angelic Wings effect from the installed Chronicle backlight graph with AssetKit (#3539).

Only the graph's plumbing is reused: one billboard layer, its emitter and its texture. Every other renderer is off. New
spawn and evolve scripts make two wings of white-gold energy: four layered ribbons a side flow from the shoulder
blades, arch out and droop, widest at mid length and tapering to the tip, with a bright core line, soft gold veils and
thin streams that trail past the tips. They breathe, carry a wave and a pulse of light from root to tip, sweep back
while the unit runs, and their tips lag a turn and settle after it.

An overlay draws at the unit's feet at world yaw 0, whatever the unit faces, and attaching it to a bone gave a broken
frame in game (#3539 movement check: every point fell to the feet and the streaks crossed the screen). So the effect
works out the facing itself, as the stock sparks work out their speed: each frame a particle compares the effect's
position (xform mask 17, translation only, as stock) with the last one it saw. While the unit moves, that direction
is the facing (a walking unit faces where it goes) and the wings go behind it (local -z, the player skeletons face +z).
A still unit keeps the last walking direction. The particles never die, and none is added after the first
1.5 s, so a long rest loses nothing; a teleport carries them along. A particle that has not yet seen a step stays
invisible, so the wings show from the first step and stay, without guessing a facing. They go when the effect
stops (the state cleared), and the overlay kills them hard on teardown.
"""

import hashlib
from pathlib import Path

SOURCE = "data/hd/vfx/particles/overlays/common/chronicle/vfx_chronicle_backlight.particles"
TARGET = "data/hd/vfx/particles/overlays/common/angelic_wings/vfx_angelic_wings.particles"

# Stock SHA-256 -> reviewed Angelic Wings SHA-256. Keep each source paired with its own verified output.
OUTPUTS = {
    # 3.3.93847: the same graph; each script pair lists its kinds in the other order, and both get the same body
    "1da66e780251884d2280e14b246f7a89df2879ba4a6483964dbf1aadc7bf3d64":
        "bce2e4073795edd3f31be64b7439596bf3217142b35c40f4f7e1c5a4478c9566",
    # 3.4.95032
    "8f79dca13d0a8c8bad2065a57ec8b0a4d9561f2936eb752b05df9a77ba25891a":
        "97e1de3ad9a9345a43e01e4bfe68e81d3c22bae5a78fb9aa2416ed33fd920ecc",
}

LAYER = "Sparks Static"
RENDERER = 7  # that layer's billboard
EMITTER = (616, 617)  # the EventMultiplier evolve pair that feeds the layer through its EventDelay
SPAWN, EVOLVE = 753, (754, 755)
RATE = "effect.dt * (effect.age() < 1.5 ? 1700.0 : 0.0)"  # about 2400 in the first 1.5 s, and no more: none dies
WHITE_GOLD = (1.6, 1.3, 0.72, 1.0)  # gold alone; where ribbons overlap, the sum burns to white

# Local units: the player skeletons stand about 6.3 to the neck and face +z, so the back is -z. Each side carries five
# ribbons fanned from its shoulder blade (0 high and long, 4 low and short); 78% of the particles fill the ribbon bodies
# across their tapering width, the rest are thin streams that run on past the ribbon tips and droop. Spawn stores only
# where a particle sits on its ribbon: _B (side, ribbon, along), _C (across, stream, phase); _9 its brightness.
SPAWN_SOURCE = """
float side = rand(0.0, 1.0) < 0.5 ? -1.0 : 1.0;
float pick = rand(0.0, 1.0);
float body = pick < 0.8 ? 1.0 : 0.0;
float along = body > 0.5 ? pow(rand(0.0, 1.0), 0.85) : rand(0.6, 1.5);
float spread = rand(-1.0, 1.0);
self._B = float3(side, floor(rand(0.0, 4.0)), along);
self._C = float3(pick < 0.26 ? spread * 0.07 : body > 0.5 ? spread : spread * 0.15, 1.0 - body, rand(0.0, 6.283185));
self._D = float3(0.0);
self.invLife = 0.0;
self._9 = rand(0.7, 1.0);
self._A = rand(0.0, 6.283185);
self._6 = float3(0.0);
self._7 = 0.0;
self._8 = xform_l2w_f_masked(float3(0.0), 17);
"""

# The stock camera-distance scale stays. _6 is the facing this particle shows (zero: no step seen yet), _8 the
# effect's position a frame ago, _D.x its smoothed speed and _D.yz the last walking direction, which it keeps turning
# to after a stop. The facing turns towards the walking direction at a rate
# that falls along the ribbon, so the tips lag and settle after a turn; speed sweeps the ribbons back and down.
# The ribbons breathe (fan angle, length) and carry a wave and a pulse of light from root to tip, idle or moving.
SEEN_FACE = "float3 target = moving ? float3(step.x / run, 0.0, step.z / run) : wanted;\n"
EVOLVE_SOURCE = """
float3 t0 = view.position(0) - effect.position();
float t1 = saturate(sqrt(dot(t0, t0)) * 0.33333334 + -294.0);
float t2 = min(t1 * t1 * (3.0 - t1 * 2.0), 1.0) * 0.5 + 1.0;
float dt = effect.dt;
float age = effect.age();
float3 here = xform_l2w_f_masked(float3(0.0), 17);
float3 step = here - self._8;
self._8 = here;
float run = sqrt(step.x * step.x + step.z * step.z);
bool moving = dt > 0.0 && run > dt * 1.0 && run < 3.0;
float speed = moving ? run / dt : 0.0;
float side = self._B.x;
float rib = self._B.y;
float along = self._B.z;
float across = self._C.x;
float stream = self._C.y;
float3 held = float3(self._6.x, 0.0, self._6.z);
float3 wanted = float3(self._D.y, 0.0, self._D.z);
float3 target = moving ? float3(step.x / run, 0.0, step.z / run) : wanted;
bool known = dot(held, held) > 0.25;
float3 turned = known ? held + (target - held) * float3(min((11.0 - 7.5 * min(along, 1.0) - 2.0 * stream) * dt, 1.0)) : target;
float tn = sqrt(dot(turned, turned));
float3 face = tn > 0.05 ? turned / float3(tn) : float3(target.z, 0.0, -target.x);
self._6 = face;
float drag = self._D.x + (speed - self._D.x) * min(dt * 2.5, 1.0);
self._D = float3(drag, target.x, target.z);
float fan = 0.55 + 0.23 * rib + 0.08 * sin(age * 0.9 + rib * 0.7 + side * 0.6) + 0.02 * drag * along;
float len = (5.4 - 0.75 * rib) * (1.0 + 0.05 * sin(age * 0.7 + rib + side));
float3 dir = float3(side * sin(fan), cos(fan), 0.0);
float3 bend = float3(side * cos(fan), -sin(fan), 0.0);
float wave = 0.1 * len * along * sin(2.3 * age - 4.0 * along + rib * 1.3 + side * 0.8 + self._C.z * stream);
float curl = (0.42 + 0.04 * rib) * len * along * along + wave;
float width = ((3.4 - 0.45 * rib) * pow(min(along, 1.0), 0.75) * pow(max(1.0 - along, 0.0), 0.9) + 0.06) * (1.0 - 0.8 * stream);
float twist = along * 0.7 + 0.3 * sin(age * 1.1 + rib + side);
float droop = stream * 1.6 * pow(max(along - 0.5, 0.0), 2.0) + 0.012 * drag * along * along * len;
float sweep = 0.45 + 2.4 * pow(along, 1.6) + 0.045 * drag * along * along * len;
float3 p = float3(side * 0.3, 5.55 - 0.12 * rib, -0.42) + dir * float3(along * len) + bend * float3(curl + across * width * cos(twist)) + float3(0.0, -droop, across * width * sin(twist) * 0.6 - sweep);
p = float3(p.x, max(p.y, 0.8), p.z);  // trailing streams never sink into the ground
float3 flow = dir * float3(len) + bend * float3(2.0 * (0.42 + 0.04 * rib) * len * along) + float3(0.0, -stream * 3.2 * max(along - 0.5, 0.0), -3.8 * pow(max(along, 0.01), 0.6));
float3 right = float3(face.z, 0.0, -face.x);
float3 w = here + right * float3(p.x) + float3(0.0, p.y, 0.0) + face * float3(p.z);
float3 axis = right * float3(flow.x) + float3(0.0, flow.y, 0.0) + face * float3(flow.z);
float core = saturate(1.0 - abs(across) * 7.0);
float veil = 1.0 - across * across * across * across;
float light = 0.55 + 0.9 * pow(0.5 + 0.5 * sin(5.0 * along - 3.2 * age + rib * 0.9 + side), 6.0);
float tip = stream > 0.5 ? saturate((1.55 - along) * 1.6) : saturate((1.0 - along) * 6.0);
float seen = dot(face, face) > 0.5 ? 1.0 : 0.0;
self._E = w;
self._F = (0.07 + 0.32 * (1.0 - core)) * (1.0 - 0.4 * min(along, 1.0)) * (1.0 - 0.6 * stream) * t2 * seen;
self._10 = axis * float3((0.16 + 0.06 * core + 0.4 * stream) * t2 / sqrt(dot(flow, flow) + 0.0001));
self._11 = (0.3 * veil + 1.3 * core) * light * tip * self._9 * (1.0 - 0.3 * stream) * seen;
self._12 = effect.isRenderingEnabled();
self.kill(!effect.isRunning());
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


def _evolve(face: str | None) -> str:
    if face is None:
        return EVOLVE_SOURCE
    if EVOLVE_SOURCE.count(SEEN_FACE) != 1:
        raise ValueError("The Angelic Wings preview facing no longer matches the evolve script")
    return EVOLVE_SOURCE.replace(SEEN_FACE, f"float3 target = {face};\n")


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
            new = _header(src) + _evolve(face)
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

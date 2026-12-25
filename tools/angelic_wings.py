"""Build the original Angelic Wings effect from the installed Chronicle backlight graph with AssetKit (#3539).

Only the graph's plumbing is reused: one billboard layer, its emitter and its texture. Every other renderer is off. Four
cubic curves per shoulder carry white cores, warm veils and a thinner strand winding around each core. A travelling
wave and a pulse of light run along the curves. They sweep back at a run and unfurl after a turn.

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
TARGET = "data/hd/vfx/particles/overlays/common/angelic_wings/vfx_angelic_wings_ribbons.particles"

# Stock SHA-256 -> reviewed Angelic Wings SHA-256. Keep each source paired with its own verified output.
OUTPUTS = {
    # 3.3.93847: the same graph; each script pair lists its kinds in the other order, and both get the same body
    "1da66e780251884d2280e14b246f7a89df2879ba4a6483964dbf1aadc7bf3d64":
        "925cf4aa48fa56163ecd0c597ab060f94d13d10ff884a19258a4403aecad8cd2",
    # 3.4.95032
    "8f79dca13d0a8c8bad2065a57ec8b0a4d9561f2936eb752b05df9a77ba25891a":
        "5164bb386c2752c47a527b5135e045b0158046b8dd95eb78eedf90d9920e4c61",
}

LAYER = "Sparks Static"
RENDERER = 7  # that layer's billboard
EMITTER = (616, 617)  # the EventMultiplier evolve pair that feeds the layer through its EventDelay
SPAWN, EVOLVE = 753, (754, 755)
RATE = "effect.dt * (effect.age() < 1.5 ? 1700.0 : 0.0)"  # about 2400 in the first 1.5 s, and no more: none dies
WHITE_GOLD = (1.8, 1.31, 0.65, 1.0)  # gold alone; where ribbons overlap, the sum burns to white

# Each span has a narrow spine, a translucent mantle and a second strand that winds around it.
# _B stores side, span and distance parameter. _C stores width coordinate, strand and thickness variation.
SPAWN_SOURCE = """
float side = rand(0.0, 1.0) < 0.5 ? -1.0 : 1.0;
float pick = rand(0.0, 1.0);
float stream = pick < 0.31 ? 1.0 : 0.0;
float along = rand(0.0, 1.0);
float spread = rand(-1.0, 1.0);
self._B = float3(side, floor(rand(0.0, 4.0)), along);
self._C = float3(pick < 0.6 ? spread * 0.06 : spread, stream, rand(0.8, 1.2));
self._D = float3(0.0);
self.invLife = 0.0;
self._9 = rand(0.7, 1.0);
self._A = rand(0.0, 6.283185);
self._6 = float3(0.0);
self._7 = 0.0;
self._8 = xform_l2w_f_masked(float3(0.0), 17);
"""

# _6 holds the shoulder facing (zero before the first step), _7 the signed angle still to travel at the tip.
# _8 tracks the last position. _D.x smooths speed and _D.yz holds the last walking direction through stops.
# The ribbons breathe (lift and reach) and carry a wave and a pulse of light from root to tip, idle or moving.
SEEN_FACE = "float3 target = moving ? float3(step.x / distance, 0.0, step.z / distance) : wanted;\n"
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
// CBVM evaluates both arms of a select, including the first stationary frame.
float speed = moving ? run / max(dt, 0.000001) : 0.0;
float distance = max(run, 0.000001);
float side = self._B.x;
float rib = self._B.y;
float along = self._B.z;
float across = self._C.x;
float stream = self._C.y;
float3 held = float3(self._6.x, 0.0, self._6.z);
float3 wanted = float3(self._D.y, 0.0, self._D.z);
float3 target = moving ? float3(step.x / distance, 0.0, step.z / distance) : wanted;
bool known = dot(held, held) > 0.25;
// Choose the turn once at the shoulder. Near a reversal, independently chasing the target
// from each point's delayed heading can send neighbouring points around opposite sides.
float turn = acos(clamp(dot(held, target), -1.0, 1.0));
float sense = held.z * target.x - held.x * target.z < 0.0 ? -1.0 : 1.0;
float angle = known && turn > 0.005 ? sense * turn * min(dt / 0.10, 1.0) : 0.0;
float3 rotated = held * float3(cos(angle)) + float3(held.z, 0.0, -held.x) * float3(sin(angle));
float3 root = known && turn > 0.005 ? rotated / float3(sqrt(max(dot(rotated, rotated), 0.0001))) : target;
self._6 = root;
// Carry the shoulder's rotation into a bounded bend. Ease it in with zero slope at the
// anchor, then let the streamers settle a little later than the cores.
float delay = 0.61 + 0.15 * stream;
float lag = self._7 * (1.0 - min(dt / delay, 1.0)) + angle;
self._7 = lag;
// Approach a 1.2 radian limit smoothly so the tips never snap when a full reversal hits it.
float bend = lag * 1.2 / sqrt(1.44 + lag * lag);
float sweep = -bend * along * along * (3.0 - 2.0 * along);
float twist = -bend * 6.0 * along * (1.0 - along);
float3 face = root * float3(cos(sweep)) + float3(root.z, 0.0, -root.x) * float3(sin(sweep));
float drag = self._D.x + (min(speed, 16.0) - self._D.x) * min(dt * 3.2, 1.0);
self._D = float3(drag, target.x, target.z);

// Cubic guide curves in the shoulder plane. The crest turns up again at its end.
// The second sweeps widest. The lower two roll under it at successively shorter reaches.
// Keep the roots inside the upper back. Depth also lifts them on screen when facing the camera.
float3 a = float3(0.36, 4.80 - 0.06 * rib, 0.56);
float3 b = rib < 0.5 ? float3(1.8, 15.6, 0.7) : rib < 1.5 ? float3(2.45, 13.1, 0.8) : rib < 2.5 ? float3(3.2, 11.5, 0.8) : float3(3.8, 9.25, 1.6);
float3 c = rib < 0.5 ? float3(5.1, 8.4, 2.4) : rib < 1.5 ? float3(6.1, 9.0, 2.7) : rib < 2.5 ? float3(5.4, 8.0, 3.2) : float3(3.3, 5.6, 3.7);
float3 d = rib < 0.5 ? float3(7.85, 14.3, 2.7) : rib < 1.5 ? float3(9.0, 11.6, 4.4) : rib < 2.5 ? float3(8.25, 6.45, 4.8) : float3(5.55, 2.9, 4.2);
float u = along;
float v = 1.0 - u;
float3 guide = a * float3(v*v*v) + b * float3(3.0*v*v*u) + c * float3(3.0*v*u*u) + d * float3(u*u*u);
float3 tangent = (b - a) * float3(3.0*v*v) + (c - b) * float3(6.0*v*u) + (d - c) * float3(3.0*u*u);
float breath = sin(1.5 * age - 1.9 * u + 0.4 * side);
float phase = 3.5 * age - 8.5 * u + 1.75 * rib + 0.45 * side;
float wave = sin(phase);
float envelope = 4.0 * u * v;
float width = envelope * (0.34 - 0.036 * rib) * (1.0 + 0.35 * cos(phase));
float offset = across * width + stream * (0.59 * envelope * sin(phase + 1.2) + 0.24 * u * u);
float3 normal = float3(-tangent.y, tangent.x, 0.0) / float3(sqrt(tangent.x*tangent.x + tangent.y*tangent.y));
float lift = u * (0.68 * breath + 0.64 * wave) - 0.12 * drag * u * u;
float trail = (0.16 * u + 0.17 * u * u) * drag;
float3 q = guide + normal * float3(offset) + float3(u * (0.34 * breath + 0.94 * stream), lift, trail + u * (0.5 * cos(phase) + 0.68 * stream));
float3 p = float3(side * q.x, max(q.y, 0.8), -q.z);
float slope = 0.68 * breath + 0.64 * wave - u * (1.29 * cos(1.5 * age - 1.9 * u + 0.4 * side) + 5.44 * cos(phase) + 0.24 * drag);
// Align elongated billboards with the bent strand, including the travelling wave's slope.
float winding = 0.59 * (4.0 * (v - u) * sin(phase + 1.2) - 8.5 * envelope * cos(phase + 1.2));
float3 tangent2 = tangent + normal * float3(stream * (winding + 0.48 * u));
// Rotate each span about its shoulder. Differentiate the same sweep to keep the streaks tangent.
float3 shoulder = float3(side * a.x, a.y, -a.z);
float3 span = p - shoulder;
float3 flow = float3(side * (tangent2.x + 0.94 * stream) + twist * span.z, tangent2.y + slope,
                     -tangent.z - 4.25 * u * wave - (0.16 + 0.34 * u) * drag - 0.68 * stream - twist * span.x);
float wingScale = 0.65;
float3 right = float3(face.z, 0.0, -face.x);
float3 base = float3(root.z, 0.0, -root.x) * float3(shoulder.x) + float3(0.0, shoulder.y, 0.0) + root * float3(shoulder.z);
float3 offsetWorld = base + (right * float3(span.x) + float3(0.0, span.y, 0.0) + face * float3(span.z)) * float3(wingScale);
float3 axis = right * float3(flow.x) + float3(0.0, flow.y, 0.0) + face * float3(flow.z);
float core = abs(across) < 0.061 ? 1.0 : 0.0;
float pulse = pow(0.5 + 0.5 * cos(7.0 * u - 3.8 * age + 0.75 * rib + 0.33 * side), 7.0);
float taper = (0.22 + 0.95 * envelope) * saturate(6.0 * v);
float light = (0.4 + 1.45 * pulse) * (0.88 + 0.12 * u);
float seen = dot(face, face) > 0.5 ? 1.0 : 0.0;
self._E = xform_l2w_f_masked(offsetWorld, 17);
self._F = (0.135 + 0.145 * (1.0 - core)) * (0.44 + (1.02 - 0.16 * rib) * taper) * (1.0 - 0.58 * stream) * self._C.z * t2 * wingScale * seen;
float extent = sqrt(dot(flow, flow) + 0.0001);
float streak = clamp(0.042 * extent, 0.52, 1.15) + 0.26 * stream;
self._10 = axis * float3(streak * t2 * wingScale / extent);
self._11 = (0.31 + 1.55 * core) * light * taper * self._9 * (1.0 - 0.55 * stream) * seen;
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


def _native_registers(script) -> None:
    """Match stock CPU_VM operand conventions that the array-based simulation does not enforce.

    The compiler can release an input before allocating the same instruction's result. A vector constructor,
    broadcast, select or engine call can then overwrite its own components, mask or context. Rotate one spare
    register per affected bank into the mapping on a collision. Read operands always use the previous mapping.
    """
    from assetkit.fx.lang.isa import C, NONE, reg, reg_cls, reg_flag, reg_idx, reg_type

    slots = {}
    spare = {}

    def physical(r):
        if r == NONE or reg_cls(r) == C:
            return r
        bank, index = reg_cls(r), reg_idx(r)
        return reg(bank, slots.get((bank, index), index), reg_type(r), reg_flag(r))

    for ins in script.code:
        if ins.name in ("st", "stz"):
            ins.regs = [physical(r) for r in ins.regs]
            continue
        if not ins.regs:
            continue
        dst = ins.regs[0]
        ins.regs = [physical(r) for r in ins.regs]
        ins.args = [(kind, physical(r)) for kind, r in ins.args]
        if ins.name in ("mul", "madd") and reg_cls(ins.regs[1]) == C:
            ins.regs[1], ins.regs[2] = ins.regs[2], ins.regs[1]  # stock puts the constant second
        if dst == NONE or ins.name not in ("vct", "dup", "sel", "call"):
            continue
        bank, index = reg_cls(dst), reg_idx(dst)
        current = reg_idx(ins.regs[0])
        inputs = ins.regs[1:] + [r for _, r in ins.args]
        if any((reg_cls(r), reg_idx(r)) == (bank, current) for r in inputs):
            if bank not in spare:
                spare[bank] = script.head[5 + bank]  # header words 6..8 count scene, uniform and particle registers
                script.head[5 + bank] += 1
            slots[bank, index], spare[bank] = spare[bank], current
            ins.regs[0] = physical(dst)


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
    # Disabling rendering still runs the scripts. Light allocates world lights and Body Glow
    # stretches an axial billboard from the unit toward HeadPosition (zero on this overlay).
    # Events are shared across platforms, but each platform has its own layer slots.
    for platform, _ in graph.platforms(pf):
        effect = graph.load(b"", pf=pf, platform=platform)
        for name in ("Light", "Body Glow"):
            layer, = (item for item in effect.layers if item.name == name)
            for index in layer.inputs:  # initial spawn and teleport
                event = effect.events[index]
                targets = [slot for slot in event.targets if slot != layer.slot]
                if targets:
                    pf.obj(event.obj).set_arr(2, targets)
                else:
                    pf.obj(event.obj).set(2, None)  # stock events with no listeners omit this field
            pf.obj(layer.slot_obj).set(1, None)
    for layer in graph.load(b"", pf=pf).layers:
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
        # base already contains the unnamed entry before EffectID. Re-declaring it appends a second terminator.
        result = lang.compile(new.replace("extern none;", ""), base=sc)
        if n in EVOLVE:
            # Stock only reads 7. Wings carry the tip lag across frames here.
            result.ext_desc[result.ext("7")][4] = 3
        _native_registers(result)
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

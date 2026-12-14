"""Build Tornado Shot's HD effects (#3429): arrow, wind burst and radial arrows.

Starts from D2R's guided arrow (safe_arrow), whose three glow ribbons are script-placed points that move with the
missile. Their scripts are rewritten: two celadon helices around an ivory-gold core in flight, three spiral arms for
the burst. Run with the pinned toolkit on PYTHONPATH and an AssetKit config that can read the game's CASC.
"""
import hashlib
import json
from pathlib import Path

from assetkit.fx import api, cbvm, graph, lang
from assetkit.view import casc

HD = Path(__file__).resolve().parents[4] / "files/data/hd"
STOCK = "data/hd/vfx/particles/missiles/safe_arrow/safe_arrow.particles"
# Script and renderer numbers below are specific to this stock graph.
STOCK_SHA = "730ff0479ce95397ed0022f64c56fa28c30d5191c08112cebfaf8ab124734a30"
IVORY = (1.0, 0.80, 0.42)
CELADON = (0.40, 0.76, 0.56)
POINTS = 40  # ribbon points (stock: 10, too few for a smooth curve)

# layer name -> stream ids: U coordinate, local position, world position, colour, enabled, fade, brightness
# (MainGlow's brightness is a layer constant, so it has none to write)
RIBBONS = {
    "headGlow - ribbon": ("5", "7", "8", "2", "A", "9", "4"),
    "InnerGlow - ribbon": ("5", "8", "9", "A", "C", "B", "4"),
    "MainGlow - ribbon": ("4", "6", "7", "8", "A", "9", None),
}

# Per ribbon: colour, alpha, width, then the shape.
ARROW = {
    "headGlow - ribbon": dict(rgb=CELADON, alpha=0.38, width=0.55, phase=0.0, radius=1.15),
    "InnerGlow - ribbon": dict(rgb=CELADON, alpha=0.75, width=0.55, phase=3.14159265, radius=1.15),
    "MainGlow - ribbon": dict(rgb=IVORY, alpha=0.22, width=1.2, phase=0.0, radius=0.0),
}
SHARD = {
    "headGlow - ribbon": dict(rgb=CELADON, alpha=0.45, width=0.45, phase=0.0, radius=0.7),
    "InnerGlow - ribbon": dict(rgb=CELADON, alpha=0.85, width=0.45, phase=3.14159265, radius=0.7),
    "MainGlow - ribbon": dict(rgb=IVORY, alpha=0.12, width=0.8, phase=0.0, radius=0.0),
}
BURST = {
    "headGlow - ribbon": dict(rgb=CELADON, alpha=0.60, width=1.3, phase=0.0),
    "InnerGlow - ribbon": dict(rgb=IVORY, alpha=0.45, width=0.9, phase=2.0943951),
    "MainGlow - ribbon": dict(rgb=CELADON, alpha=0.24, width=1.5, phase=4.1887902),
}
BURST_SECONDS = 9 / 25


def flight(head, tail, wavelength, fade_from=None):
    """Helix around the flight axis (local z), wide at the tail and closed on the arrowhead."""
    fade = "1.0" if fade_from is None else f"saturate(({7 / 25 + 0.04} - effect.age()) / {7 / 25 + 0.04 - fade_from})"

    def shape(s):
        radius = s["radius"]
        return f"""
float z = lerp({tail}, {head}, u);
float a = {s['phase']} + ({head} - z) * {6.2831853 / wavelength} - effect.age() * 26.0;
float r = {radius} * sqrt(saturate(1.0 - u));
float3 p = float3(cos(a) * r, sin(a) * r, z);
float k = saturate(u * 1.7) * {fade};
float w = {s['width']} * (0.35 + 0.65 * u);
"""
    return shape


def burst(s):
    """One arm of a three-arm spiral that snaps open, turns and is gone at the ninth frame."""
    return f"""
float t = saturate(effect.age() / {BURST_SECONDS});
float e = 1.0 - (1.0 - t) * (1.0 - t) * (1.0 - t);
float a = {s['phase']} + u * 3.9 + e * 2.6;
float r = (1.6 + 6.4 * e) * u + 0.3;
float3 p = float3(cos(a) * r, u * e * 0.8, sin(a) * r);
float k = saturate((1.0 - t) * 2.0) * (0.2 + 0.8 * u);
float w = {s['width']} * (1.0 - 0.65 * t) * saturate(u * (1.06 - u)) * 3.2;  // thin where the curve is tight, or it folds
"""


def ribbon_edits(effect, styles, shape):
    edits = []
    for layer in effect.layers:
        if layer.name not in RIBBONS:
            continue
        tex_u, local, world, colour, enabled, fade, brightness = RIBBONS[layer.name]
        style = styles[layer.name]
        spawn = f"""
extern float U = "{tex_u}";
extern float3 Local = "{local}";
float u = saturate(float(__call<int>("extractPayloadElementI1_int_pCtxS", 2)) / {POINTS - 1}.0);
U = 1.0 - u;
Local = float3(u, 0.0, 0.0);
"""
        if brightness:
            spawn += f'extern float Bright = "{brightness}";\nBright = 0.8 + 0.6 * u;\n'
        r, g, b = style["rgb"]
        evolve = f"""#kind {{kind}}
extern float3 Local = "{local}";
extern float3 World = "{world}";
extern float4 Colour = "{colour}";
extern float Width = "0";
extern bool Enabled = "{enabled}";
extern float Fade = "{fade}";
extern float Seen = "__a_Fade";
float u = Local.x;
{shape(style)}
float4 c = float4({r}, {g}, {b}, {style['alpha']} * k);
Colour = lerp(c, float4(_pksi_vvGetVfxAttenuation_SI(effect.position())) * c, 0.5);
Width = w;
World = xform_l2w_f_masked(p, 19);
Enabled = effect.isRenderingEnabled();
Fade = Seen;
"""
        edits.append(dict(op="script", script=layer.spawn_script, text=spawn))
        for script in layer.evolve_scripts:
            edits.append(dict(op="script", script=script,
                              text=evolve.replace("{kind}", str(effect.scripts[script].raw_kind))))
    return edits


def apply(data, edits):
    """AssetKit's edits; its api path (unlike graph.apply_edits) also compiles `.hfx` script text."""
    return api.apply_ops(data, edits)[0]


def rewrite(data, script, old, new):
    """Replace text in a script's decompiled source: a constant change that keeps the rest of the behaviour."""
    scripts = {s.obj + 1: s for s in cbvm.scripts(api.parse_file(data))}
    source = lang.decompile(scripts[script])
    if old not in source:
        raise ValueError(f"script {script}: no '{old}'")
    return apply(data, [dict(op="script", script=script, text=source.replace(old, new))])


def particle(stock, styles, shape, extra=(), rewrites=()):
    effect = graph.load(stock)
    data = stock
    # The spawner of the three ribbons: POINTS points instead of 10.
    multiplier = next(layer for layer in effect.layers if "MainGlow - ribbon" in layer.children)
    for script in multiplier.evolve_scripts:
        data = rewrite(data, script, "10.0", f"{POINTS}.0")
    for script, old, new in rewrites:
        data = rewrite(data, script, old, new)
    return apply(data, ribbon_edits(effect, styles, shape) + list(extra))


def write_json(path, value):
    path.write_bytes(json.dumps(value, separators=(",", ":")).encode())


def unit_json(root, name, height, model_scale):
    """safe_arrow's unit with our particle; model_scale None leaves the arrow model out."""
    unit = json.loads(root.find("data/hd/missiles/safe_arrow.json").read_bytes())
    unit["name"] = name
    entity = next(e for e in unit["entities"] if e["name"] == "entity_vfx1")
    parts = {c["type"]: c for c in entity["components"]}
    vfx, model = parts["VfxDefinitionComponent"], parts["ModelDefinitionComponent"]
    transform = parts["TransformDefinitionComponent"]
    vfx["filename"] = f"data/hd/vfx/particles/missiles/tornado_shot/{name}.particles"
    transform["position"]["y"] = height
    entity["components"] = [vfx, transform]
    unit["dependencies"]["particles"] = [{"path": vfx["filename"]}]
    if model_scale is None:
        unit["dependencies"]["models"] = []
    elif model_scale == 1.0:
        entity["components"].append(model)
    else:  # its own entity, so the scale leaves the effect alone
        scaled = json.loads(json.dumps(transform))
        scaled["scale"] = dict.fromkeys("xyz", model_scale)
        unit["entities"].append(dict(type="Entity", name="entity_arrow", id=entity["id"] + 1,
                                     components=[model, scaled]))
    write_json(HD / "missiles" / f"{name}.json", unit)


def build(root):
    stock = root.find(STOCK).read_bytes()
    if hashlib.sha256(stock).hexdigest() != STOCK_SHA:
        raise ValueError("Check the script numbers against the updated safe_arrow particle")
    layers = {layer.name: layer for layer in graph.load(stock).layers}
    light_spawn = layers["Light"].spawn_script
    stock_colour = "float4(1.0, 0.9473069, 0.79910296, 0.15)"
    sheath = f"float4({', '.join(map(str, CELADON))}, 0.12)"
    enabled = "self._D = effect.isRenderingEnabled();"
    small_cone = '\nextern float3 Scale = "1";\nScale = float3(0.55, 2.2, 0.55);'
    textures = graph.load(stock).strings
    card, = [t for t in textures if t.endswith("/T_FX_gritty_glowcard.texture")]
    trail, = [t for t in textures if t.endswith("/FX_T_HOGM_Trail_01_rotated_padded_faded.texture")]
    effects = {
        "pd2r_tornado_shot": particle(
            stock, ARROW, flight(head=3.5, tail=-14.0, wavelength=9.0),
            rewrites=[(s, stock_colour, sheath) for s in layers["Mesh:Trail"].evolve_scripts]),
        # Eight at once: no light and no sheath; the shock cone, which reads as the arrowhead, is drawn smaller.
        "pd2r_tornado_shot_shard": particle(
            stock, SHARD, flight(head=2.8, tail=-6.0, wavelength=5.0, fade_from=0.2),
            extra=[dict(op="enable", renderer=0, on=False), dict(op="remove_layer", layer="Light")],
            rewrites=[(s, "float3(3.0, 3.0, ", "float3(2.0, 2.0, ") for s in layers["Mesh:Arrow"].evolve_scripts]
            + [(s, enabled, enabled + small_cone) for s in layers["Mesh:Cone"].evolve_scripts]),
        "pd2r_tornado_shot_burst": particle(
            stock, BURST, burst,
            # MainGlow's round glow card shows radial spikes on a curved strip: give it the other arms' trail.
            extra=[dict(op="remove_layer", layer=name)
                   for name in ("Mesh:Trail", "Mesh:Arrow", "Mesh:Cone", "SnowDust")]
            + [dict(op="texture", replace={card: trail})],
            rewrites=[(light_spawn, "rand(1.6, 2.0)", "rand(0.7, 0.7)")]),
    }
    folder = HD / "vfx/particles/missiles/tornado_shot"
    folder.mkdir(parents=True, exist_ok=True)
    for name, data in effects.items():
        (folder / f"{name}.particles").write_bytes(data)
    unit_json(root, "pd2r_tornado_shot", 5.0, 1.0)
    unit_json(root, "pd2r_tornado_shot_shard", 5.0, 0.7)
    unit_json(root, "pd2r_tornado_shot_burst", 4.0, None)
    path = HD / "missiles/missiles.json"
    models = json.loads(path.read_bytes())
    models |= {"tornadoshot": "pd2r_tornado_shot", "tornadoshotshard": "pd2r_tornado_shot_shard",
               "tornadoshotburst": "pd2r_tornado_shot_burst"}
    write_json(path, models)


if __name__ == "__main__":
    root = casc.from_site()
    try:
        build(root)
    finally:
        root.close()

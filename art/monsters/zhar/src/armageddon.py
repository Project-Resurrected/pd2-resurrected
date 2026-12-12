"""Build Zhar-only HD effects from the stock missile definitions and particles."""
import json
from pathlib import Path

from assetkit.fx import graph
from assetkit.view import casc

HD = Path(__file__).resolve().parents[4] / "files/data/hd"
BLUE = "data/hd/vfx/textures/m3d/rathmaBone/rathmaBone_flame_gradient.texture"


def write(path, data):
    path.write_bytes(json.dumps(data, separators=(",", ":")).encode())


def variant(root, source, name, entity, tint=None):
    unit = json.loads(root.find(f"data/hd/missiles/{source}.json").read_bytes())
    unit["name"] = name
    layer = next(e for e in unit["entities"] if e["name"] == entity)
    unit["entities"] = [unit["entities"][0], layer]
    parts = layer["components"]
    vfx = next(c for c in parts if c["type"] == "VfxDefinitionComponent")
    for component in parts[:]:
        if "sourceSkill" in component:
            if component["sourceSkill"] == "Armageddon":
                component["sourceSkill"] = "ZharArmageddon"
            else:
                # The ring comes from an orb hit, so even Nova's empty skill filter hides it.
                parts.remove(component)
    if tint:
        data = root.find(vfx["filename"]).read_bytes()
        effect = graph.load(data)
        ramps = {s: BLUE for s in effect.strings if "/T_FX_flame_gradient" in s}
        edits = [dict(op="texture", replace=ramps)]
        layer = next(layer for layer in effect.layers if layer.name == tint)
        for color in layer.colors:
            r, g, b, a = color["value"]
            edits.append(dict(op="color", layer=tint, index=color["index"], value=[b, g, r, a]))
        # The rock's smoke and sparks carry their own RGB curves outside the flame ramp.
        for sampler in effect.samplers:
            if sampler.layer not in ("smoke", "sparks", "Sparklobes") or sampler.kind != "curve":
                continue
            if sampler.data["dim"] in (3, 4):
                curves = {key: [[b, g, r, *alpha] for r, g, b, *alpha in sampler.data[key]]
                          for key in ("values", "tangents_in", "tangents_out")}
                edits.append(dict(op="curve", sampler=sampler.obj, times=sampler.data["times"], **curves))
        target = f"data/hd/vfx/particles/missiles/zhar/{name}.particles"
        path = HD / target.removeprefix("data/hd/")
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(graph.apply_edits(data, edits))
        vfx["filename"] = target
        unit["dependencies"]["textures"].append({"path": BLUE})
    unit["dependencies"]["particles"] = [{"path": vfx["filename"]}]
    write(HD / "missiles" / (name + ".json"), unit)


def build(root):
    variant(root, "electric_nova", "zhar_electric_nova", "entity_vfx1")
    # The rock effect includes its trail. The stock tail definition has no particles.
    variant(root, "expansion_armageddon_rock", "zhar_armageddon_rock", "entity_vfx1", "RockMissile")
    variant(root, "exp_arrow_explode", "zhar_armageddon_burst", "entity_vfx_armageddon", "light")
    path = HD / "missiles/missiles.json"
    models = json.loads(path.read_bytes())
    for key, model in (("ZharNovaOrbHitMissile", "zhar_electric_nova"),
                       ("Zhararmageddonrock", "zhar_armageddon_rock"),
                       ("Zhararmageddonexplosion", "zhar_armageddon_burst")):
        models[key] = models[key.lower()] = model
    models["zhar_nova_orb_hit_missile"] = "zhar_electric_nova"
    write(path, models)


if __name__ == "__main__":
    root = casc.from_site()
    try:
        build(root)
    finally:
        root.close()

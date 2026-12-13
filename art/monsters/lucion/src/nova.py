"""Rebuild the moving Lucion Nova from a stock D2R data directory with pinned AssetKit."""
import hashlib
import json
import sys
from pathlib import Path

from assetkit.fx import graph

DATA = Path(__file__).resolve().parents[4] / "files/data"
MODEL = "lucion_nova_arc"


def build(stock):
    unit = json.loads((stock / "hd/missiles/chainlightningbolt.json").read_bytes())
    vfx, = [c for e in unit["entities"] for c in e["components"] if c["type"] == "VfxDefinitionComponent"]
    source = (stock / vfx["filename"].lower().removeprefix("data/")).read_bytes()
    # Renderer numbers are specific to this stock Lightning_lightningStrike graph.
    if hashlib.sha256(source).hexdigest() != "b1605a8abfb09b6a3f4b6c83e64a15b3761f5235b6452e217232fd55ce6a546b":
        raise ValueError("Check the glow renderers against the updated Chain Lightning particle")
    effect = graph.apply_edits(source, [
        dict(op="enable", renderer=[5, 6], on=False),
        dict(op="remove_layer", layer="Light"),
    ])
    particle = f"hd/vfx/particles/missiles/lightning_strike/{MODEL}.particles"
    (DATA / particle).parent.mkdir(parents=True, exist_ok=True)
    (DATA / particle).write_bytes(effect)
    unit["name"] = MODEL
    vfx["filename"] = "data/" + particle
    unit["dependencies"]["particles"] = [{"path": vfx["filename"]}]
    folder = DATA / "hd/missiles"
    (folder / f"{MODEL}.json").write_text(json.dumps(unit, indent=2), encoding="utf-8", newline="\n")

    # Draw once on each moving carrier. The stationary hits would leave a trail.
    path = folder / "missiles.json"
    models = json.loads(path.read_bytes())
    for carrier in ("lucionnovaslow", "lucionnovafast"):
        models[carrier] = MODEL
        models[carrier + "hit"] = "null"
    path.write_bytes(json.dumps(models, separators=(",", ":")).encode())


if __name__ == "__main__":
    build(Path(sys.argv[1]))

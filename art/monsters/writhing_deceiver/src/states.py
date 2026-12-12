"""Bind the VI render states after AssetKit builds the donor machine."""
import json
from pathlib import Path

folder = Path("stage/overlay/hd/character/enemy/writhing_deceiver")
path = next(folder.glob("*state_machine.json"))
machine = json.loads(path.read_text())
clips = json.loads(Path("stage/author.json").read_text())["clips"]
states = {s["stateId"]: s for s in machine["states"]}
assert states[2]["_name"] == "Walk" and states[2]["animationBindings"]["hth"] == ["walk"]
states[2]["modeId"] = 2
# SummonViperUniqueMap requests S2 while the summon appears. VI has no skill.
states[9]["animationBindings"]["hth"] = ["neutral"]
# No sequence skill on VI. Do not inherit Charge.
keep = {0, 1, 2, 3, 4, 5, 9, 12, 13}
machine["states"] = [s for i, s in states.items() if i in keep]
machine["transitions"] = [g for g in machine["transitions"] if g["from"] in keep]
for group in machine["transitions"]:
    group["settings"] = [e for e in group["settings"] if e["to"] in keep]
for state in machine["states"]:
    assert set(state["animationBindings"]["hth"]) <= clips.keys()
machine["animations"] = [a for a in machine["animations"] if a["name"] in clips]
machine["dependencies"]["animations"] = [{"path": a["filename"]} for a in machine["animations"]]
path.write_bytes(json.dumps(machine, indent=1).encode())

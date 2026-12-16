"""Rest-space fire anchors shared by HD particles and Blender Legacy pins."""

import json
from pathlib import Path

import numpy as np

# rest targets in game axes. Crest follows chest, as does the full bone mesh.
TARGETS = [
    ("back", "chest", (0, 10, -0.98), 0.87),
    ("shoulder_R", "R_Clavicle", (-1.09, 9.84, -0.24), 0.8),
    ("shoulder_L", "L_Clavicle", (1.09, 9.84, -0.24), 0.8),
    ("spire", "chest", (-1.42, 14.63, -1.36), 0.42),
    ("spire_L", "chest", (1.25, 12.36, -1.2), 0.36),
    ("crown", "chest", (0, 13.44, -1.32), 0.38),
    ("inner_R", "chest", (-0.65, 13.9, -1.34), 0.38),
    ("inner_L", "chest", (0.67, 12.93, -1.22), 0.36),
    ("shoulder_blade_R", "chest", (-0.78, 10.25, -0.76), 0.72),
    ("shoulder_blade_L", "chest", (0.78, 10.25, -0.76), 0.72),
    ("hand_R", "R_Wrist", None, 0.36),
    ("hand_L", "L_Wrist", None, 0.36),
]


def anchors(world):
    """Yield D2R rest points before HD-only particle source compensation."""
    geometry = json.loads(Path(__file__).with_name("crest_geometry.json").read_text())
    # The approved pitch moved low_cathedral vertices in Blender, independent
    # of the spine refit. Convert the original game-space anchors once.
    to_blender = np.array([[1, 0, 0, 0], [0, 0, -1, 0], [0, 1, 0, 0], [0, 0, 0, 1]])
    crest = to_blender.T @ geometry["transform"] @ to_blender
    for name, bone, point, size in TARGETS:
        if bone.endswith("_Wrist"):
            knuckles = [world[f"{bone[0]}_finger_{ray}_A"][:3, 3] for ray in "AB"]
            point = 0.24 * world[bone][:3, 3] + 0.76 * np.mean(knuckles, axis=0)
        elif bone == "chest":
            point = (crest @ [*point, 1])[:3]
        yield name, bone, np.array(point), size


def load_bind(path):
    with np.load(path) as bind:
        return dict(zip(bind["names"].tolist(), bind["world"], strict=True))

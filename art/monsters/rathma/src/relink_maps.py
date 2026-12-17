"""Relink the reviewed master in memory before HD export and Legacy rendering."""
import json
import os
from pathlib import Path, PureWindowsPath

import bpy

root = Path(os.environ.get("RATHMA_MAPS", "parts")).resolve()
expected = set(json.loads(Path("src/maps.json").read_bytes()))
linked = set()
for image in bpy.data.images:
    if image.source != "FILE" or image.packed_file:
        continue
    # The saved links use Windows separators even on other build hosts.
    relative = PureWindowsPath(image.filepath).as_posix().rsplit("/parts/", 1)[-1]
    if relative not in expected:
        raise ValueError(f"Unrecognized map for {image.name}")
    image.filepath = str(root / relative)
    image.reload()
    linked.add(relative)
if linked != expected:
    raise ValueError(f"Missing Blender maps: {sorted(expected - linked)}")

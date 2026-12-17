# Adds the glow_s0..1 models' LOD records to model_lod_desc.bin; `author index` only writes torso.model.
# py -3 index_glow.py <stage dir> <model_lod_desc.bin>   (PYTHONPATH = toolkit)
import sys
from pathlib import Path
import numpy as np
from assetkit.formats import d2r_mesh, model_lod_desc

stage, table = Path(sys.argv[1]), Path(sys.argv[2])
folder = stage / "overlay" / "hd/character/enemy/rathmabone"
own = {}
for s in range(2):
    lods = []
    for k in range(5):
        _g, tree = d2r_mesh.load_model(folder / ("glow_s%d_lod%d.model" % (s, k)))
        lods.append({"flipbook": 0, "meshes": [{"bounds": (tuple(m["ExtendedData"].obj["bbMin"]), tuple(m["ExtendedData"].obj["bbMax"])),
                                                 "layer": 1, "bones": len(m["BoneBindings"]), "format": 0x04} for m in tree["Meshes"]]})
    b = [mm["bounds"] for l in lods for mm in l["meshes"]]
    own["data/hd/character/enemy/rathmabone/glow_s%d.model" % s] = {"bounds": (tuple(np.min([x[0] for x in b], 0)), tuple(np.max([x[1] for x in b], 0))),
                                                              "model_type": 256, "lods": lods}
# Drop the replaced torso and glow streams after all three entries are current.
table.write_bytes(model_lod_desc.compact(model_lod_desc.add_own(table.read_bytes(), own)))
print("index:", ", ".join(own), "in", table)

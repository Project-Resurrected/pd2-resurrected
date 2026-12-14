"""Tornado Shot's three HD effects are wired to their own committed particles (#3429)."""
import json
import unittest

from data_tables import ROOT

HD = ROOT / "files/data/hd/missiles"


class TornadoShotHD(unittest.TestCase):
    def test_units(self):
        models = json.loads((HD / "missiles.json").read_bytes())
        # missile -> (model, scales of the arrow models it draws)
        for missile, model, arrows in (("tornadoshot", "pd2r_tornado_shot", [1.0]),
                                       ("tornadoshotshard", "pd2r_tornado_shot_shard", [0.7]),
                                       ("tornadoshotburst", "pd2r_tornado_shot_burst", [])):
            with self.subTest(missile=missile):
                self.assertEqual(models[missile], model)
                unit = json.loads((HD / f"{model}.json").read_bytes())
                entities = [{c["type"]: c for c in e["components"]} for e in unit["entities"]]
                paths = [e["VfxDefinitionComponent"]["filename"] for e in entities if "VfxDefinitionComponent" in e]
                path = paths[0]
                if missile == "tornadoshotburst":
                    self.assertEqual(paths[1:], ["data/hd/vfx/particles/missiles/expansion_twister/vfx_druid_twister.particles"])
                self.assertEqual(path, f"data/hd/vfx/particles/missiles/tornado_shot/{model}.particles")
                self.assertEqual(unit["dependencies"]["particles"], [{"path": p} for p in paths])
                self.assertTrue((ROOT / "files" / path).is_file())
                self.assertEqual([e["TransformDefinitionComponent"]["scale"]["x"] for e in entities
                                  if "ModelDefinitionComponent" in e], arrows)


if __name__ == "__main__":
    unittest.main()

"""tools/native_lava_overlay.py: the preset merge's checks. No game data."""
import copy
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import native_lava_overlay as nlo  # noqa: E402


def entity(i, model):
    return {"name": f"e{i}", "id": i, "components": [{"type": "ModelDefinitionComponent", "filename": f"data/hd/{model}.model"}]}


PRESET = {"entities": [entity(1, "a"), entity(2, "b"), entity(3, "a")],
          "dependencies": {"models": [{"path": "data/hd/a.model"}, {"path": "data/hd/b.model"}], "textures": [], "particles": [], "physics": []},
          "terrain": {}}


class NativeLavaOverlay(unittest.TestCase):
    def merge(self, *frags):
        return nlo.merge_preset(copy.deepcopy(PRESET), list(frags))

    def test_merge(self):
        got = self.merge({"replace_model": {"data/hd/a.model": "data/hd/n.model"}, "remove": ["e2"]},
                         {"add": [entity(4, "x")], "deps": {"particles": ["data/hd/p.particles"]}})
        self.assertEqual([e["components"][0]["filename"][8:-6] for e in got["entities"]], ["n", "n", "x"])
        self.assertEqual([d["path"][8:-6] for d in got["dependencies"]["models"]], ["n", "x"])
        self.assertEqual(got["dependencies"]["particles"], [{"path": "data/hd/p.particles"}])

    def test_terrain(self):
        def ground(i):
            e = entity(i, "ground")
            return {**e, "components": [{"type": "TerrainDefinitionComponent"}, *e["components"]]}

        got = self.merge({"terrain": ground(8)}, {"add": [entity(9, "x")]})
        self.assertEqual(got["terrain"], ground(8))
        self.assertEqual(got["entities"].count(ground(8)), 1)   # the only copy D2R reads
        self.assertIn({"path": "data/hd/ground.model"}, got["dependencies"]["models"])
        for frags in ([{"terrain": ground(8)}, {"terrain": ground(9)}], [{"terrain": ground(8), "add": [ground(9)]}],
                      [{"terrain": ground(8), "add": [entity(8, "x")]}], [{"terrain": entity(8, "ground")}]):
            with self.assertRaises(nlo.OverlayError):
                self.merge(*frags)

    def test_merge_refuses(self):
        for frag in ({"add": [entity(1, "x")]}, {"add": [{**entity(9, "x"), "name": "e1"}]}, {"remove": ["none"]},
                     {"replace_model": {"data/hd/none.model": "data/hd/n.model"}}):
            with self.assertRaises(nlo.OverlayError):
                self.merge(frag)


if __name__ == "__main__":
    unittest.main()

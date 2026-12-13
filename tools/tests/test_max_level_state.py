"""Cosmetic states must never overlap a gameplay state or another reward."""
import json
import re
import unittest
from pathlib import Path

import data_tables

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "plugin/common/cosmetic_aura.h"


class MaxLevelState(unittest.TestCase):
    def test_constant_is_the_maxlevelset_row(self):
        data_tables.need(self)
        row = int(re.search(r"MaxLevelState = (\d+);", SOURCE.read_text(encoding="utf-8")).group(1))
        self.assertEqual(data_tables.rows("states")[row]["state"], "maxlevelset")

    def test_solo_markers_and_hd_bindings(self):
        data_tables.need(self)
        bosses = re.findall(r'\{(\d+), (\d+), "(\w+)"\}', SOURCE.read_text(encoding="utf-8"))
        self.assertEqual([(c, name) for c, _, name in bosses], [("4", "dclone"), ("6", "rathma"), ("8", "lucion")])
        for _, row, name in bosses:
            state = data_tables.rows("states")[int(row)]
            self.assertEqual((state["state"], state["overlay1"], state["overlay2"]), (name+"set", name+"_aura", ""))
            overlay = next(r for r in data_tables.rows("overlay") if r["overlay"] == state["overlay1"])
            base = ROOT / "files/data/hd/overlays" / overlay["Character"]
            obj = json.loads((base / (name+"_aura.json")).read_bytes())
            path = obj["dependencies"]["particles"][0]["path"]
            self.assertEqual(path, obj["entities"][0]["components"][0]["filename"])
            self.assertIn("/"+name+"_aura/", path)
            self.assertTrue((ROOT / "files" / path).is_file())


if __name__ == "__main__":
    unittest.main()

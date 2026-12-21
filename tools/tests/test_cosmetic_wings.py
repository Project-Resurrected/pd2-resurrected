"""The Wings prototype (#3534): its own display state, overlay and HD definition, apart from the backlights."""
import json
from pathlib import Path
import re
import unittest

import data_tables

ROOT = Path(__file__).resolve().parents[2]
HEADER = (ROOT / "plugin/common/cosmetic_aura.h").read_text(encoding="utf-8")


def constant(name):
    return int(re.search(rf"constexpr int {name} = (\d+);", HEADER)[1])


class CosmeticWings(unittest.TestCase):
    def test_state_is_its_own_and_unique(self):
        states = data_tables.committed_rows("states")
        ids = [int(r["*ID"]) for r in states]
        self.assertEqual(len(ids), len(set(ids)))
        self.assertEqual(ids, list(range(len(ids))))  # the row index is the state id
        state = states[constant("WingsState")]
        self.assertEqual((state["state"], state["overlay1"]), ("cosmeticwings", "cosmetic_wings"))
        backlights = {constant("MaxLevelState"), constant("GenesisState"), 218}
        backlights |= {int(n) for n in re.findall(r"\{\d+, (\d+), \"", HEADER)}
        self.assertNotIn(constant("WingsState"), backlights)

    def test_overlay_and_hd_definition(self):
        rows = [r for r in data_tables.committed_rows("overlay") if r["overlay"] == "cosmetic_wings"]
        self.assertEqual(len(rows), 1)
        definition = json.loads((ROOT / "files/data/hd/overlays" / rows[0]["Character"] / "cosmetic_wings.json").read_bytes())
        self.assertEqual((definition["type"], definition["name"]), ("OverlayDefinition", "cosmetic_wings"))
        vfx = [c["filename"] for e in definition["entities"] for c in e["components"]]
        self.assertEqual(vfx, [d["path"] for d in definition["dependencies"]["particles"]])


if __name__ == "__main__":
    unittest.main()

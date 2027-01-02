"""The monsters with art of our own have a body motion for each of their sequence skills (#4056): D2R picks the HD clip
of a sequence skill by skill id, and without a state for that id the body keeps still while the skill runs."""
import json
import unittest
from pathlib import Path

import data_tables

ROOT = Path(__file__).resolve().parents[2]
ENEMY = ROOT / "files/data/hd/character/enemy"
SEQUENCE_MODE = 14


class OriginalMonsterSequences(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)
        self.units = json.loads((ENEMY.parent / "monsters.json").read_bytes())
        self.skills = {r["skill"]: int(r["*Id"]) for r in data_tables.rows("skills") if r["*Id"]}

    def machine(self, unit):
        path, = (ENEMY / unit).glob("*_state_machine.json")
        return json.loads(path.read_bytes())

    def test_every_sequence_skill_has_a_state(self):
        ours = {json.loads(p.read_bytes())["unit"] for p in (ROOT / "art/monsters").glob("*/monster.json")}
        checked = set()
        for row in data_tables.rows("monstats"):
            unit = self.units.get(row["Id"])
            if unit not in ours:
                continue
            skills = {row[f"Skill{n}"] for n in range(1, 9) if row[f"Sk{n}mode"].startswith("seq_")}
            states = {s["skillIndex"] for s in self.machine(unit)["states"]
                      if s["modeId"] == SEQUENCE_MODE and any(s["animationBindings"].values())}
            for skill in skills:
                with self.subTest(monster=row["Id"], skill=skill):
                    self.assertIn(self.skills[skill], states)
                    checked.add(row["Id"])
        self.assertLessEqual({"leoricMapBoss", "WarlordOfBlood", "Lucion"}, checked)

    def test_leoric_runs_as_he_charges(self):
        # as D2R's own Duriel does: the walk clip, repeated until the charge ends
        machine = self.machine("pd2r_leoric")
        charge, = [s for s in machine["states"] if s["modeId"] == SEQUENCE_MODE]
        self.assertEqual((charge["skillIndex"], charge["loopCount"], charge["animationBindings"]),
                         (self.skills["MonCharge"], 0, {"hth": ["walk"]}))
        spec = json.loads((ROOT / "art/monsters/leoric/monster.json").read_bytes())
        self.assertEqual(spec["skills"], {str(self.skills["MonCharge"]): {"name": "MonCharge", "clips": ["walk"], "loop": True}})


if __name__ == "__main__":
    unittest.main()

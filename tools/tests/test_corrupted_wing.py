"""core-rules lets D2R load a Valkyrie Wing with the one corruption that gives a helm all skills (#3889): its code and bonus."""
import csv
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


class CorruptedWing(unittest.TestCase):
    def test_the_rule_names_the_outcome_that_gives_a_helm_all_skills(self):
        source = (ROOT / "plugin/core-rules/item/load_check.cpp").read_text("utf-8")
        code, bonus = (re.search(rf"int32_t {name} = (\d+);", source)[1] for name in ("AllSkillsOutcome", "AllSkillsOutcomeBonus"))
        inputs = set()
        with open(ROOT / "files/data/global/excel/cubemain.txt", encoding="cp1252", newline="") as file:
            for row in csv.DictReader(file, delimiter="\t", quoting=csv.QUOTE_NONE):
                if row["enabled"] != "1" or not row["input 1"].startswith("helm"):
                    continue
                mods = {row[f"mod {i}"]: (row[f"mod {i} min"], row[f"mod {i} max"]) for i in range(1, 6)}
                with self.subTest(row["description"]):
                    self.assertEqual("allskills" in mods, mods.get("corrupt") == (code, code))
                    if "allskills" in mods:
                        self.assertEqual(mods["allskills"], (bonus, bonus))
                        inputs.add(row["input 1"])
        self.assertLessEqual({"helm,nos", "helm,sock,uni"}, inputs)


if __name__ == "__main__":
    unittest.main()

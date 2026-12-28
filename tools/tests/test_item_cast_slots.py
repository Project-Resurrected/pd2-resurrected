"""#4002: the server runs an item cast's ItemEffect function, as the client does, so the two agree on where a nova is.

Cast Triggers' server_proc_aim clears D2R's item effect flag, and the server then runs srvdofunc: the novas' ring was around
the caster. item_cast_start.cpp keeps that option's other half, the missiles' start at the caster.
"""
import tomllib
import unittest
from pathlib import Path

import data_tables

ROOT = Path(__file__).resolve().parents[2]
CONFIG = ROOT / "companions/config/ruffneckk-cast-triggers.toml"
RULE = ROOT / "plugin/core-rules/skill/item_cast_start.cpp"


class ItemCastSlots(unittest.TestCase):
    def test_cast_triggers_leaves_the_item_effect_flag_alone(self):
        aim = tomllib.loads(CONFIG.read_text(encoding="utf-8"))["proc_presentation"]
        self.assertIs(aim["server_proc_aim"], False)
        self.assertIs(aim["client_proc_aim"], True)

    def test_core_rules_starts_the_missiles_at_the_caster(self):
        self.assertIn("PD2R_RULE(InstallItemCastStart,", RULE.read_text(encoding="utf-8"))

    def test_these_skills_need_their_item_effect(self):
        data_tables.need(self)
        rows = {r["skill"]: r for r in data_tables.rows("skills")}
        for skill, normal, item, client in (("Nova", "22", "187", "10"), ("Frost Nova", "22", "187", "10"),
                                            ("Chain Lightning", "26", "151", "96")):
            r = rows[skill]
            self.assertEqual((r["srvdofunc"], r["ItemEffect"], r["ItemCltEffect"]), (normal, item, client), skill)


if __name__ == "__main__":
    unittest.main()

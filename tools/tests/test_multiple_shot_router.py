"""#1056, #3777: srvdofunc 190 (the router) takes Multiple Shot, Multiple Shot Proc and TraitorBossStunSpear, by skill id."""
import re
import unittest
from pathlib import Path

import data_tables

ROOT = Path(__file__).resolve().parents[2]
ROUTED = {"Multiple Shot", "Multiple Shot Proc", "TraitorBossStunSpear"}


class MultipleShotRouter(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)

    def test_each_skill_gets_the_router_slot(self):
        routed = {r["skill"]: r["srvdofunc"] for r in data_tables.rows("skills")}
        for skill in ROUTED:
            self.assertEqual(routed[skill], "190", skill)

    def test_outer_missiles_of_each_player_skill_keep_their_effects(self):
        # #3777: split_throw.cpp flags the outer missiles of srvdofunc 189 and 190; crushing_blow.cpp lets the flagged hits
        # of these skills run Open Wounds, Crushing Blow, Blind and Slow, as PD2 does. TraitorBossStunSpear is a monster's.
        text = (ROOT / "plugin/core-rules/item/crushing_blow.cpp").read_text("utf-8")
        ids = re.search(r"OuterEffectSkills\[\] = \{([\d, ]+)\}", text).group(1).split(", ")
        flagged = {r["*Id"] for r in data_tables.rows("skills")
                   if r["srvdofunc"] in ("189", "190") and r["skill"] in {"Split Throw", "Multiple Shot", "Multiple Shot Proc"}}
        self.assertEqual(set(ids), flagged)
        self.assertEqual(len(flagged), 3)


if __name__ == "__main__":
    unittest.main()

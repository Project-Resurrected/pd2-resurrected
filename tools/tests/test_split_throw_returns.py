"""Split Throw's weapons fly back to the thrower: the server and each client start the same row (#4011)."""
import csv
import re
import unittest
from pathlib import Path

from data_tables import committed_csv_rows

CORE_RULES = Path(__file__).resolve().parents[2] / "plugin/core-rules"


class SplitThrowReturns(unittest.TestCase):
    def test_both_halves_start_the_same_return(self):
        rows = {row["Missile"]: row for row in committed_csv_rows("missiles", quoting=csv.QUOTE_NONE)}
        for weapon in ("axe", "knife", "jav", "glaive", "pilum"):
            with self.subTest(weapon=weapon):
                thrown, back = rows[f"splitthrow{weapon}"], rows[f"splitthrow{weapon}return"]
                self.assertEqual((thrown["pSrvHitFunc"], thrown["HitSubMissile1"]), ("65", back["Missile"]))
                self.assertEqual((thrown["pCltHitFunc"], thrown["CltHitSubMissile1"]), ("73", back["Missile"]))
                self.assertEqual(thrown["pCltDoFunc"], "82")
                self.assertEqual((back["pSrvDoFunc"], back["pCltDoFunc"]), ("46", "78"))

    def test_a_missing_client_entry_leaves_the_server_half_on(self):
        # a slot installs when every entry of its label resolved (entry_uses.h): the server's step must not wait for the client's
        slots = re.findall(r'PD2R_SLOT\(\d+, (\w+), (\d+), .*?"(return[^"]*)"\)', (CORE_RULES / "skill_functions.cpp").read_text("utf-8"))
        self.assertEqual({(table, slot): label for table, slot, label in slots}, {
            ("MissileSrvHit", "65"): "return spawn", ("MissileSrvDo", "46"): "return",
            ("MissileCltDo", "78"): "return drawn", ("MissileCltHit", "73"): "return drawn", ("MissileCltDo", "82"): "return drawn"})
        uses = dict(re.findall(r'PD2R_USES\("slot", "(return[^"]*)", (.*)\)', (CORE_RULES / "entry_uses.inc").read_text("utf-8")))
        for label in ("return", "return spawn"):
            self.assertNotRegex(uses[label], r"sig::(Client|MissileClt)", label)
        self.assertRegex(uses["return drawn"], "MissileCltHitTable")


if __name__ == "__main__":
    unittest.main()

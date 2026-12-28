"""#3963: a runeword PD2 added under a name D2R knows (Phoenix in a staff) has D2R's translations of that name."""
import json
import unittest

import data_tables


class RunewordNames(unittest.TestCase):
    def test_a_name_d2r_translates_is_translated_on_every_row(self):
        data_tables.need(self)
        used = {r["Name"] for r in data_tables.rows("runes") if r["complete"] == "1"}
        for folder in ("strings", "strings-legacy"):
            texts = json.loads((data_tables.DATA / f"local/lng/{folder}/item-runes.json").read_text(encoding="utf-8-sig"))
            d2r = {e["enUS"]: e for e in texts if e["Key"][:8] == "Runeword" and e["Key"][8:].isdigit()}
            shared = [e for e in texts if e["Key"] in used and e["enUS"] in d2r]
            self.assertLessEqual({"Phoenix Staff", "Wind Staff", "Wind Throwable", "Loyalty Bow", "Loyalty Spear", "Purity"},
                                 {e["Key"] for e in shared})
            bad = [(folder, e["Key"], lang) for e in shared for lang, text in d2r[e["enUS"]].items()
                   if lang not in ("id", "Key") and e[lang] != text]
            self.assertEqual(bad, [])


if __name__ == "__main__":
    unittest.main()

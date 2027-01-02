"""Map stat lines print the value first, then descstr2. In the other languages that text is D2R's own line without its
number, so nothing that held the number may stay behind, and no line may be left in English."""
import json
import re
import unittest

import data_tables

LEFT_BEHIND = re.compile(r"[（(]\s*[)）]|（[^（）]*の）|[:：]\s*$|\sdel?$|%")


class MapStatLanguages(unittest.TestCase):
    def test_map_stat_lines_read_right_in_every_language(self):
        data_tables.need(self)
        used = {r["descstr2"] for r in data_tables.rows("itemstatcost")
                if r["descfunc"] in ("6", "7", "8", "9") and r["descstr2"].endswith("Map")}
        self.assertLessEqual({"ModStr1jMap", "ModStr5qMap", "ModitemdamFireskMap", "strModMagicDamageMap"}, used)
        for folder in ("strings", "strings-legacy"):
            path = data_tables.DATA / f"local/lng/{folder}/item-modifiers.json"
            texts = {e["Key"]: e for e in json.loads(path.read_text(encoding="utf-8-sig"))}
            for key in sorted(used):
                own = {lang: text for lang, text in texts[key].items() if lang not in ("id", "Key")}
                with self.subTest(folder=folder, key=key):
                    self.assertEqual({la: t for la, t in own.items() if LEFT_BEHIND.search(t)}, {})
                    self.assertEqual([la for la, t in own.items() if la != "enUS" and t == own["enUS"]], [])


if __name__ == "__main__":
    unittest.main()

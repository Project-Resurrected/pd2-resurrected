"""#3935: some of D2R's line functions end the line with a stock text, picked by its id. A few of those texts are a whole line of their own in D2R."""
import json
import unittest

import data_tables as dt

ENDS_WITH = {  # line function -> the texts it can append, read from D2R's tooltip code
    "8": ["StrSkill10"], "12": ["StrSkill15", "StrSkill16"], "16": ["StrSkill20"], "17": ["StrSkill34"], "19": ["StrSkill26", "StrSkill36"],
    "20": ["StrSkill23"], "21": ["StrSkill23"], "28": ["StrSkill18"], "29": ["StrSkill26"], "32": ["StrSkill23"], "37": ["StrSkill26"],
    "57": ["StrSkill15", "StrSkill16"],
}


class SkilldescAppendedTexts(unittest.TestCase):
    def setUp(self):
        dt.need(self)
        self.lines = [(r["skilldesc"], r[f"{p}line{i}"], r[f"{p}texta{i}"]) for r in dt.committed_rows("skilldesc")
                      for p in ("desc", "dsc2", "dsc3") for i in range(1, 8) if r.get(f"{p}line{i}")]
        self.texts = {folder: {e["Key"]: e for f in sorted((dt.DATA / f"local/lng/{folder}").glob("*.json"))
                               for e in json.loads(f.read_text(encoding="utf-8-sig"))} for folder in ("strings", "strings-legacy")}

    def test_no_line_ends_with_another_lines_text(self):
        for row, function, _ in self.lines:
            for key in ENDS_WITH.get(function, ()):
                self.assertNotIn("%", self.texts["strings"][key]["enUS"], f"{row}: line function {function} appends {key}")

    def test_fire_claws_firestorm_line(self):
        self.assertEqual([(row, function) for row, function, text in self.lines if text == "StrFireclaw"], [("fire claws", "75")])  # 75 fills the text in
        for folder, texts in self.texts.items():
            for lang, text in texts["StrFireclaw"].items():
                if lang not in ("id", "Key"):
                    self.assertEqual(text.count("%d"), 2, (folder, lang))


if __name__ == "__main__":
    unittest.main()

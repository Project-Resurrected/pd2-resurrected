"""A gem or rune stack lists its bonuses in the player's language, with D2R's own line for each property."""
import json
import re
import unittest

import data_tables

HEADINGS = {"Helms": "StrGemX1", "Shields": "StrGemX2", "Weapons": "StrGemX3", "Armor": "StrGemX4"}
# D2R has no words for these two
ENGLISH = re.compile(r"\s*|Can be inserted into socketed items.*|\+\d+ Open Wounds Damage Per Second")


def numbers(line):
    return sorted(re.findall(r"\d+", line))


class GemRuneStackLanguages(unittest.TestCase):
    def test_stack_texts_match_the_english_line_by_line(self):
        data_tables.need(self)
        stacks = {r["spelldescstr"] for r in data_tables.rows("misc") if r["spelldescstr"].startswith("SpellDescStr")}
        self.assertGreater(len(stacks), 40)
        for folder in ("strings", "strings-legacy"):
            lng = data_tables.DATA / f"local/lng/{folder}"
            texts = {e["Key"]: e for name in ("ui", "item-modifiers")
                     for e in json.loads((lng / f"{name}.json").read_text(encoding="utf-8-sig"))}
            self.assertEqual(texts["SpellDescStrR08S"]["deDE"].split("\n")[1:3],  # Ral
                             [f"{texts[h]['deDE']} {texts['ModStr1j']['deDE'] % n}" for h, n in (("StrGemX2", 35), ("StrGemX1", 30))])
            for key in sorted(stacks):
                english = texts[key]["enUS"].split("\n")
                for lang in set(texts[key]) - {"id", "Key", "enUS"}:
                    with self.subTest(folder=folder, key=key, lang=lang):
                        lines = texts[key][lang].split("\n")
                        self.assertEqual([numbers(line) for line in lines], [numbers(line) for line in english])
                        for ours, line in zip(lines, english):
                            if ENGLISH.fullmatch(line):
                                self.assertEqual(ours, line)
                                continue
                            self.assertNotEqual(ours, line)
                            self.assertNotIn("++", ours)
                            heading = HEADINGS.get(line.split(":")[0])
                            if heading and lang in texts[heading]:
                                self.assertTrue(ours.startswith(texts[heading][lang].strip()), ours)


if __name__ == "__main__":
    unittest.main()

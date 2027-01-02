"""A text the tables print is not empty in any language, and its percent signs are written as %%."""
import json
import re
import unittest

import data_tables

CODE = re.compile(r"%%|%\+?\d(?!\d*[a-z])|%[-+]?\d*[a-z]|%")


class TextsInEveryLanguage(unittest.TestCase):
    def test_no_text_is_blank_or_has_a_stray_percent_sign(self):
        data_tables.need(self)
        used = {cell for table in ("skilldesc", "itemstatcost", "misc") for row in data_tables.rows(table)
                for column, cell in row.items() if "str" in column or "text" in column}
        for folder in ("strings", "strings-legacy"):
            for name in ("item-modifiers", "skills", "ui"):
                path = data_tables.DATA / f"local/lng/{folder}/{name}.json"
                texts = [e for e in json.loads(path.read_text(encoding="utf-8-sig")) if e["Key"] in used and e["enUS"].strip()]
                self.assertGreater(len(texts), 2)
                with self.subTest(folder=folder, file=name):
                    self.assertEqual([(e["Key"], lang) for e in texts for lang, text in e.items()
                                      if lang not in ("id", "Key") and not text.strip()], [])
                    self.assertEqual([(e["Key"], lang) for e in texts if "%d" in e["enUS"] or "%+d" in e["enUS"]
                                      for lang, text in e.items() if lang not in ("id", "Key") and "%" in CODE.findall(text)], [])


if __name__ == "__main__":
    unittest.main()

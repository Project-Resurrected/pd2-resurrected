"""#3936: D2R's line functions 31 and 36 print a text with the line's number filled in, so a text without %d loses the number."""
import json
import unittest

import data_tables as dt


class SkilldescCounts(unittest.TestCase):
    def test_a_line_with_a_number_has_a_place_for_it(self):
        dt.need(self)
        lines = [(r["skilldesc"], f"{p}line{i}", key) for r in dt.committed_rows("skilldesc") for p in ("desc", "dsc2", "dsc3")
                 for i in range(1, 8) if r.get(f"{p}line{i}") in ("31", "36") for key in (r[f"{p}texta{i}"], r[f"{p}textb{i}"]) if key]
        self.assertIn(("raise skeleton archer", "dsc2line1", "StrSkeleArchers"), lines)
        for folder in ("strings", "strings-legacy"):
            texts = {e["Key"]: e for f in sorted((dt.DATA / f"local/lng/{folder}").glob("*.json"))
                     for e in json.loads(f.read_text(encoding="utf-8-sig"))}
            for row, line, key in lines:
                for lang, text in texts.get(key, {}).items():  # D2R's own texts are not in our legacy folder
                    if lang not in ("id", "Key"):
                        self.assertRegex(text, r"%\+?d", (folder, row, line, key, lang))


if __name__ == "__main__":
    unittest.main()

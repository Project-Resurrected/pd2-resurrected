"""#3961: the label under a pet icon is printed as the string file has it, so a word meant for item names shows its tags."""
import json
import re
import unittest

import data_tables

TAG = re.compile(r"\[(?:ms|fs|ns|mp|fp|np|nl|pl)\]")
NAMES = ("name", "overridename1", "overridename2", "overridename3")


def strings(folder, name):
    return {e["Key"]: e for e in json.loads((data_tables.DATA / f"local/lng/{folder}/{name}.json").read_text("utf-8-sig"))}


class PetLabels(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)
        self.labels = {r[c] for r in data_tables.rows("pettype") for c in NAMES if r[c]}

    def test_no_label_is_an_item_name_word(self):
        self.assertEqual(self.labels & set(strings("strings", "item-nameaffixes")), set())

    def test_no_label_holds_a_grammar_tag(self):
        texts = {}
        for path in (data_tables.DATA / "local/lng/strings").glob("*.json"):
            texts.update(strings("strings", path.stem))
        tagged = {(k, lang) for k in self.labels for lang, text in texts[k].items() if TAG.search(str(text))}
        self.assertEqual(tagged, set())

    def test_the_vines_have_pd2s_words_in_english_and_d2rs_names_elsewhere(self):
        names = {r["pet type"]: r["name"] for r in data_tables.rows("pettype")}
        for folder in ("strings", "strings-legacy"):
            ui = strings(folder, "ui")
            for pet, english, full in (("vine", "Carrion", "strUI9"), ("vine2", "Solar", "strUI10")):
                self.assertEqual(ui[names[pet]], {**ui[full], "id": ui[names[pet]]["id"], "Key": names[pet], "enUS": english})

    def test_every_label_is_in_the_legacy_texts_too(self):
        texts = {k for p in (data_tables.DATA / "local/lng/strings-legacy").glob("*.json") for k in strings("strings-legacy", p.stem)}
        self.assertEqual({r["name"] for r in data_tables.rows("pettype") if r["pet type"] in ("vine", "vine2", "shadowwarrior")} - texts, set())


if __name__ == "__main__":
    unittest.main()

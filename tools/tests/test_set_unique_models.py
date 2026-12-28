"""A set or unique item is the same item in the bag, in the hand and on the ground (#3859).

HD draws the model in the hand and on the ground from sets.json or uniques.json by name alone (93847 0x662700). The bag
uses that entry only when the item or its base names a picture of its own (0xc7903); otherwise it shows the base item.
"""
import json
import re
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from tests import data_tables as dt  # noqa: E402


def entries(name):
    return {k: v for e in json.loads(dt.text(f"hd/items/{name}.json")) for k, v in e.items()}


class SetUniqueModels(unittest.TestCase):
    def test_an_item_without_its_own_picture_draws_its_base_items_model(self):
        dt.need(self)
        bases = {r["code"]: r for t in ("weapons", "armor", "misc") for r in dt.rows(t) if r["code"]}
        assets = entries("items")
        wrong = {}
        for table, names, code, picture in (("setitems", "sets", "item", "setinvfile"),
                                            ("uniqueitems", "uniques", "code", "uniqueinvfile")):
            models = entries(names)
            for r in dt.rows(table):
                base = bases.get(r[code])
                if base is None or r["spawnable"] != "1" or r["invfile"] or base.get(picture):
                    continue
                key = re.sub(r"[ -]", "_", r["index"].lower()).replace("'", "")
                model = models.get(key, {}).get("normal")
                if model and model != assets[r[code]]["asset"]:
                    wrong[r["index"]] = (model, assets[r[code]]["asset"])
        self.assertEqual(wrong, {})


if __name__ == "__main__":
    unittest.main()

"""The closed padlock's "it's locked" line (#4079): inventory_lock.h names every class's sounds.txt row."""
import re
import unittest
from pathlib import Path

import data_tables

ROOT = Path(__file__).resolve().parents[2]


class LockedLine(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)
        self.sounds = data_tables.rows("sounds")

    def test_every_class_has_its_own_line(self):
        header = (ROOT / "plugin/core-ui/inventory_lock.h").read_text(encoding="utf-8")
        ids = [int(n) for n in re.search(r"LockedLines\[\] = \{([\d, ]+)\}", header)[1].split(",")]
        classes = [row["class"].lower() for row in data_tables.rows("charstats") if row["class"] != "Expansion"]
        self.assertEqual([self.sounds[i]["Sound"] for i in ids], [f"{name}_needkey_2" for name in classes])

    def test_the_line_is_the_same_in_hd(self):
        """The packet names the classic row, which has no Redirect: HD plays it too, on the twin of its own channel."""
        by_name = {row["Sound"]: row for row in self.sounds}
        for name, row in by_name.items():
            if name.endswith("_needkey_2"):
                hd = by_name[name.replace("_needkey_2", "_needkey_hd2")]
                with self.subTest(name):
                    self.assertEqual((row["Redirect"], row["Channel"], hd["Channel"]),
                                     ("", "vo/eax/player-dialog_sd", "vo/eax/player-dialog_hd"))
                    differs = {column for column in row if row[column] != hd[column]}
                    self.assertEqual(differs, {"Sound", "*Index", "Channel"})


if __name__ == "__main__":
    unittest.main()

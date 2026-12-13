"""Legacy sprites used by the client in both graphics modes."""
import csv
import unittest
from pathlib import Path


class OverlaySprites(unittest.TestCase):
    def test_teleport_debuff_uses_stock_teleport_sprite(self):
        table = Path(__file__).resolve().parents[2] / "files/data/global/excel/overlay.txt"
        with table.open(encoding="utf-8-sig", newline="") as source:
            rows = csv.DictReader(source, delimiter="\t")
            sprites = {row["overlay"]: row["Filename"] for row in rows}
        self.assertEqual(sprites["teleport"], "Teleport")
        self.assertEqual(sprites["teleport_debuff"], sprites["teleport"])

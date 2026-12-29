"""PD2 Teleport 3 uses the classic Act I slots even in later acts (#4037)."""
import csv
import sys
import unittest
from collections import Counter
from pathlib import Path

from data_tables import committed_csv_rows

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import map_objects as maps  # noqa: E402

LEVELS = {189: "Realm of Terror", 194: "Sanctuary Of Sin Map", 212: "Imperial Boss Map"}
# Per variant in lvlprest order, counts of PD2 slots 137 (xy), 138 (x), 139 (y).
COUNTS = {189: [(4, 18, 18), (3, 22, 15), (4, 15, 16)],
          194: [(0, 0, 15), (2, 6, 5), (0, 0, 12)],
          212: [(0, 3, 0)]}


class TeleportBlockers(unittest.TestCase):
    def test_levels_keep_teleport_1(self):
        rows = committed_csv_rows("levels", quoting=csv.QUOTE_NONE)
        by_id = {r["Id"]: r for r in rows}
        by_name = {r["Name"]: r for r in rows}
        for level, name in LEVELS.items():
            self.assertIs(by_id[str(level)], by_name[name], name)
            self.assertEqual(by_name[name]["Teleport"], "1", name)
        # Duriel's lair keeps PD2 mode 2, and the cut Monastery Map uses D2R mode 1.
        for name, mode in (("Act 2 - Duriel's Lair", "2"), ("Monastery Map", "1")):
            self.assertEqual(by_name[name]["Teleport"], mode, name)

    def test_negative_blockers_in_every_native_variant(self):
        presets = committed_csv_rows("lvlprest", quoting=csv.QUOTE_NONE)
        objects = {r["Class"]: r["*ID"] for r in committed_csv_rows("objects", quoting=csv.QUOTE_NONE)}
        self.assertEqual([objects["blocker_teleport_" + suffix] for suffix in ("xy", "x", "y")],
                         ["631", "632", "633"])
        for level, expected in COUNTS.items():
            layouts = [row[f"File{i}"] for row in presets if row["LevelId"] == str(level)
                       for i in range(1, 7) if row[f"File{i}"].lower().endswith(".ds1")]
            actual = []
            for name in layouts:
                act, units = maps.ds1_objects(ROOT / "files/data/global/tiles" / name)
                slots = Counter(act * 150 + index for kind, index in units if kind == 2 and index < 0)
                actual.append(tuple(slots[i] for i in (137, 138, 139)))
            self.assertEqual(actual, expected, level)


if __name__ == "__main__":
    unittest.main()

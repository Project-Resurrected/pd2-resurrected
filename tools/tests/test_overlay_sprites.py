"""Legacy sprites used by the client in both graphics modes."""
import csv
import json
import re
import sys
import unittest
from pathlib import Path, PureWindowsPath

ROOT = Path(__file__).resolve().parents[2]
DATA = ROOT / "files/data"
sys.path.insert(0, str(ROOT / "tools"))
import pd2_overlays_hd  # noqa: E402
import pd2_table  # noqa: E402

sys.path.insert(0, str(pd2_table.toolkit(ROOT)))
from assetkit.formats import dcc  # noqa: E402
from assetkit.fx import graph  # noqa: E402

# PD2R runtime class, overlay name and PD2 animation length.
CLASSES = {
    336: ("grimward_bottom", 21),
    339: ("dark_pact_hit", 13),
    340: ("vengeance_hit", 14),
    345: ("aura_magicgoldfind", 21),
    347: ("rathma_aura", 20),
    351: ("sacrifice_explosion", 13),
    357: ("tpotcold_debuff", 16),
    358: ("tpotltng_debuff", 16),
    359: ("toppvp_aura", 20),
    360: ("rakanoth_steal_1", 16),
    361: ("rakanoth_steal_2", 16),
    362: ("rakanoth_steal_3", 16),
    364: ("lucion_aura", 20),
    365: ("lucion_t8_aura", 31),
    366: ("holygrail_aura", 20),
}


class OverlaySprites(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with (DATA / "global/excel/overlay.txt").open(encoding="utf-8-sig", newline="") as source:
            cls.rows = [r for r in csv.DictReader(source, delimiter="\t") if r["overlay"] != "Expansion"]

    def test_teleport_debuff_uses_stock_teleport_sprite(self):
        sprites = {row["overlay"]: row["Filename"] for row in self.rows}
        self.assertEqual(sprites["teleport"], "Teleport")
        self.assertEqual(sprites["teleport_debuff"], sprites["teleport"])

    def test_legacy_animations_decode_at_runtime_paths(self):
        for index, (name, count) in CLASSES.items():
            with self.subTest(overlay=name):
                row = self.rows[index]
                self.assertEqual(row["overlay"], name)
                path = DATA / "global/overlays" / (row["Filename"].replace("\\", "/") + ".dcc")
                directions = dcc.decode(path.read_bytes())
                self.assertEqual(len(directions), int(row["NumDirections"]))
                frames = directions[0][-1]
                self.assertEqual(len(frames), count)
                self.assertTrue(all(any(frame[-1]) for frame in frames))
                self.assertGreater(len({frame[-1] for frame in frames}), 1)

    def test_custom_overlay_cache_keys_are_distinct(self):
        # SpriteCache looks up the direction offsets by name before adding
        # the overlays/ or missiles/ folder. CorpseExplodeGuts has four
        # missile directions but only one in our overlay (#3337).
        def key(filename):
            return PureWindowsPath(filename).stem.casefold()

        keys = {key(self.rows[i]["Filename"]) for i in CLASSES}
        self.assertEqual(len(keys), len(CLASSES))
        others = {key(r["Filename"]) for i, r in enumerate(self.rows) if i not in CLASSES}
        for table in ("missiles", "weapons", "armor", "misc", "uniqueitems", "setitems", "itemtypes"):
            with (DATA / f"global/excel/{table}.txt").open(encoding="latin-1", newline="") as source:
                rows = csv.DictReader(source, delimiter="\t")
                fields = [f for f in rows.fieldnames if f in ("CelFile", "flippyfile", "invfile",
                          "uniqueinvfile", "setinvfile") or f.startswith("InvGfx")]
                self.assertTrue(fields, table)
                others.update(key(row[f]) for row in rows for f in fields if row[f])
        self.assertFalse(keys & others, keys & others)

        # Also catch loose sprites that have no explicit table filename.
        expected = {DATA / "global/overlays" / (self.rows[i]["Filename"].replace("\\", "/") + ".dcc")
                    for i in CLASSES}
        matches = {p for p in (DATA / "global").rglob("*") if p.suffix.lower() in (".dcc", ".dc6")
                   and p.stem.casefold() in keys}
        self.assertEqual(matches, expected)

    def test_hd_components_match_import_and_dependencies(self):
        rules = pd2_overlays_hd.read_lines(ROOT / "merge/vfx-overlays.tsv")
        for index, (name, _) in CLASSES.items():
            with self.subTest(overlay=name):
                folder = self.rows[index]["Character"]
                key = re.sub(r"([a-z])(\d)", r"\1_\2", name)
                doc = json.loads((DATA / "hd/overlays" / folder / f"{key}.json").read_text("utf-8"))
                self.assertEqual(doc["name"], key)
                paths = [c["filename"] for entity in doc["entities"] for c in entity["components"]
                         if c["type"] == "VfxDefinitionComponent"]
                self.assertEqual(len(paths), 1)
                self.assertEqual(paths, [d["path"] for d in doc["dependencies"]["particles"]])
                donor, asset = rules[name]
                if asset:
                    self.assertEqual(paths[0], "data/" + asset)
                    effect = graph.load((DATA / asset).read_bytes())
                    self.assertTrue(any(r.enabled for r in effect.renderers))
                else:
                    self.assertTrue(paths[0].startswith(f"data/hd/vfx/particles/overlays/{folder}/{donor}/"))

"""PD2's alternate item skins (plugin/core-rules/item/alt_skins.cpp) against the tables, the sprites and PD2's odds."""
import csv
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
RULE = ROOT / "plugin/core-rules/item/alt_skins.cpp"
ORMUS = ROOT / "plugin/core-rules/item/ormus.cpp"
EXCEL = ROOT / "files/data/global/excel"
SPRITES = ROOT / "files/data/hd/global/ui/items"
SKIN = re.compile(r'\{"((?:[^"\\]|\\.)*)", (\d+), (\d+), ([15]),\s*\{([^}]*)\}\}')
ORMUS_SKILL = re.compile(r"\{(\d+), ([012])\}")

# PD2 S14 ProjectDiablo.dll's table (static initializer 0x100cdc60): unique -> (1 in N, item_shiny_appearance value).
PD2 = {
    "Shaftstop": (130, 5), "Harlequin Crest": (110, 5), "Stormshield": (90, 5), "Mang Song's Lesson": (40, 5),
    "Fenris": (140, 5), "Buriza-Do Kyanon": (100, 1), "Earthshifter": (50, 1), "Giantskull": (60, 1),
    "Ribcracker": (60, 1), "Headhunter's Glory": (60, 1), "Herald of Zakarum": (50, 1), "Fleshripper": (110, 1),
    "Chance Guards": (160, 1), "Venom Grip": (160, 1), "Wartraveler": (60, 1), "Hellslayer": (160, 1),
    "Stormspire": (60, 1), "Medusa's Gaze": (80, 1), "String of Ears": (140, 1), "Guardian Angel": (80, 1),
    "The Grandfather": (60, 1), "The Spirit Shroud": (140, 1), "Ormus' Robes": (60, 1),
}


def skins():
    rows = []
    for name, rid, n, value, sprites in SKIN.findall(RULE.read_text(encoding="utf-8")):
        rows.append({"name": name, "id": int(rid), "n": int(n), "value": int(value),
                     "sprites": re.findall(r'"([^"]+)"', sprites)})
    return rows


def table(name):
    with open(EXCEL / name, encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f, delimiter="\t"))


class AltSkins(unittest.TestCase):
    def test_pd2s_items_odds_and_values(self):
        self.assertEqual({r["name"]: (r["n"], r["value"]) for r in skins()}, PD2)
        self.assertEqual(len(skins()), 23)
        self.assertIn("d2r::RandomBelow(seed, static_cast<uint32_t>(skin->n)) != 0", RULE.read_text(encoding="utf-8"))

    def test_ids_match_uniqueitems_rows_by_name(self):
        names = [r["index"] for r in table("uniqueitems.txt") if r["index"] != "Expansion"]
        ids = {}
        for i, name in enumerate(names):
            ids.setdefault(name, i)
        for r in skins():
            with self.subTest(r["name"]):
                self.assertEqual(ids.get(r["name"]), r["id"])

    def test_stat_and_property_exist(self):
        self.assertTrue(any(r["Stat"] == "item_shiny_appearance" and r["*ID"] == "396" for r in table("itemstatcost.txt")))
        prop = next(r for r in table("properties.txt") if r["code"] == "shiny-appearance")
        self.assertEqual(prop["stat1"], "item_shiny_appearance")

    def test_stat_prints_no_line_of_its_own(self):
        # descfunc 30 with no strings printed an empty tooltip line; the rule's listener prints "Anniversary Edition"
        row = next(r for r in table("itemstatcost.txt") if r["Stat"] == "item_shiny_appearance")
        self.assertEqual((row["descfunc"], row["descpriority"]), ("", "255"))

    def test_name_stub_calls_the_pointer_after_it(self):
        # `call [rip+disp32]` at offset 14 must land on the gate pointer written right after the stub's code
        body = re.search(r"AltNameStub\[\] = \{([^}]*)\}", RULE.read_text(encoding="utf-8")).group(1)
        code = bytes(int(b, 16) for b in re.findall(r"0x([0-9a-f]{2})", body))
        self.assertEqual(code[14:16], b"\xff\x15")
        self.assertEqual(20 + int.from_bytes(code[16:20], "little"), len(code))
        self.assertEqual(code[-1:], b"\xc3")

    def test_every_sprite_ships_both_files_and_nothing_else(self):
        expected = set()
        for r in skins():
            for sprite in r["sprites"]:
                self.assertIn(sprite.split("/")[0], ("armor", "weapon"))  # the resolver adds this folder itself
                for suffix in (".sprite", ".lowend.sprite"):
                    path = SPRITES / f"{sprite}{suffix}"
                    with self.subTest(str(path)):
                        self.assertTrue(path.is_file())
                        self.assertEqual(path.read_bytes()[:4], b"SpA1")
                    expected.add(path)
        self.assertEqual(len(expected), 50)
        self.assertEqual(set(SPRITES.rglob("pd2r_alt_*")), expected)

    def test_ormus_elements_cover_its_skills(self):
        rule = RULE.read_text(encoding="utf-8")
        mapped = {int(s): int(e) for s, e in ORMUS_SKILL.findall(rule.split("OrmusSkills[][2] = {")[1].split("};")[0])}
        listed = re.search(r"SorceressSkills\[\] = \{([^}]*)\}", ORMUS.read_text(encoding="utf-8")).group(1)
        self.assertEqual(sorted(mapped), sorted(int(s) for s in listed.split(",")))
        etype = {int(r["*Id"]): r["EType"] for r in table("skills.txt") if r["*Id"].isdigit()}
        for skill, element in mapped.items():
            with self.subTest(skill):
                self.assertEqual(etype[skill], ("fire", "cold", "ltng")[element])
        ormus = next(r for r in skins() if r["name"] == "Ormus' Robes")
        self.assertEqual([s.rsplit("_", 1)[1] for s in ormus["sprites"]], ["fire", "cold", "lightning"])


if __name__ == "__main__":
    unittest.main()

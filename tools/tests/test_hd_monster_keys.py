"""Every spawnable monstats Id (levels, superuniques, superuniques, minions) has an exact-case key in hd/character/monsters.json (#1399)."""
import json
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from tests import data_tables as dt  # noqa: E402

def spawnable():
    ids = set()
    for lv in dt.rows("levels"):
        for k, v in lv.items():
            if v and k.rstrip("0123456789") in ("mon", "nmon", "umon"):
                ids.add(v)
    ids.update(r["Class"] for r in dt.rows("superuniques") if r["Class"])
    stats = {r["Id"]: r for r in dt.rows("monstats")}
    todo = list(ids)
    while todo:  # minions spawn with their leader
        r = stats.get(todo.pop())
        for m in (r["minion1"], r["minion2"]) if r else ():
            if m and m not in ids:
                ids.add(m)
                todo.append(m)
    return ids


class HdMonsterKeys(unittest.TestCase):
    def test_the_cow_king_and_dark_elder_keep_their_own_models(self):  # #3740: D2R picks them by these classes (735, 736)
        dt.need(self)
        stats = {r["Id"]: r for r in dt.rows("monstats")}
        classes = {r["Superunique"]: r["Class"] for r in dt.rows("superuniques")}
        models = json.loads((dt.DATA / "hd/character/monsters.json").read_text(encoding="utf-8"))
        look = {"Id", "*hcIdx", "BaseId", "TransLvl", "MinGrp", "MaxGrp", "MonStatsEx"}  # the rest is PD2's monster, unchanged
        for boss, own, number, pd2 in (("The Cow King", "cowking", "735", "hellbovine"), ("Dark Elder", "darkelder", "736", "zombie5")):
            with self.subTest(boss):
                self.assertEqual((classes[boss], stats[own]["*hcIdx"], models[own]), (own, number, own))
                self.assertEqual([c for c in stats[own] if c not in look and stats[own][c] != stats[pd2][c]], [])

    def test_invader_skeletons_have_a_model_part_for_every_look(self):  # #3884
        dt.need(self)
        key = "InvaderNecromancerSkeleton"
        models = json.loads(dt.text("hd/character/monsters.json"))
        self.assertEqual(models[key], "necroskeleton")
        self.assertIn(f"{key}\tnecroskeleton", (dt.ROOT / "merge/monsters-hd.tsv").read_text().splitlines())
        self.assertEqual([(r["Id"], r["TransLvl"]) for r in dt.rows("monstats") if r["MonStatsEx"] == key], [(key, "0")])  # 3 is Burning Dead's red
        looks = dt.rows("monstats2")
        invader, = [r for r in looks if r["Id"].lower() == key.lower()]
        self.assertEqual((invader["Id"], invader["*hcIdx"]), (key, ""))
        by_id = {r["Id"]: r for r in looks}
        # HD UnitPartComponent tags, not mesh filenames. nil intentionally omits a part.
        variants = {
            "HDv": "lit med hvy", "TRv": "lit hvy", "LGv": "lit hvy",
            "Rav": "lit des med hvy", "Lav": "lit des med hvy", "SHv": "nil buc lrg kit sml", "S1v": "nil lit", "S2v": "nil lit",
        }
        for col, tags in variants.items():
            self.assertEqual(set(invader[col].split(",")), set(tags.split()), col)
            self.assertEqual(invader[col], by_id["necroskeleton"][col], col)
        # RHv too: the summon's hand list is mostly not weapons, and an area shares at most three looks.
        self.assertEqual(set(invader["RHv"].split(",")), {"axe", "fla", "hax", "mac", "scm"})
        # The player summon would change corpse selection, Revive and SkeletonRaise.
        for col in invader.keys() - variants.keys() - {"Id", "*hcIdx"}:
            self.assertEqual(invader[col], by_id["skeleton4"][col], col)

    def test_every_spawnable_id_has_exact_key(self):
        dt.need(self)
        keys = set(json.loads(dt.text("hd/character/monsters.json")))
        known = {r["Id"] for r in dt.rows("monstats")}
        lower = {k.lower() for k in known}
        ids = spawnable()
        near = sorted(i for i in ids if i not in known and i.lower() in lower)
        self.assertEqual(near, [], "references that differ from a monstats Id only by case")
        missing = sorted(i for i in ids if i in known and i not in keys)
        self.assertEqual(missing, [], "monsters.json lacks exact-case keys")


if __name__ == "__main__":
    unittest.main()

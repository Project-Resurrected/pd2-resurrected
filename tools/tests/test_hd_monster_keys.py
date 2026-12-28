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
        # HD draws a body part only in the exact variant monstats2 rolls (93847 0x964d92). These skeletons roll skeleton4's
        # lit, med or hvy parts, and D2R's necroskeleton model has no med torso or legs: they walked without them.
        dt.need(self)
        models = json.loads(dt.text("hd/character/monsters.json"))
        row = next(r for r in dt.rows("monstats") if r["Id"] == "InvaderNecromancerSkeleton")
        self.assertEqual(row["MonStatsEx"], "skeleton4")
        self.assertEqual(models[row["Id"]], models[row["MonStatsEx"]])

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

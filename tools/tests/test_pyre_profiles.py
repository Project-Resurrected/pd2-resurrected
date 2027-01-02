"""Pyre uses the first matching rule. Check the shipped files, independently of the builder."""
import csv
import json
import unittest
from pathlib import Path

PROFILES = Path(__file__).resolve().parents[2] / "companions/config/filter"


class PyreProfileTests(unittest.TestCase):
    def test_shield_threshold_is_attainable(self):
        excel = Path(__file__).resolve().parents[2] / "files/data/global/excel"
        with (excel / "armor.txt").open(encoding="latin-1") as stream:
            group = next(r["auto prefix"] for r in csv.DictReader(stream, delimiter="\t") if r["code"] == "pab")
        with (excel / "automagic.txt").open(encoding="latin-1") as stream:
            maximum = max(int(r["mod1max"]) for r in csv.DictReader(stream, delimiter="\t")
                          if r["group"] == group and r["spawnable"] == "1" and r["mod1code"] == "res-all")
        profiles = list(PROFILES.glob("pd2r-*.json"))
        self.assertEqual(len(profiles), 7)
        for path in profiles:
            rules = json.loads(path.read_text(encoding="utf-8"))["rules"]
            shows = [r.get("show", {}).get("conditions", {}) for r in rules]
            shield = next(c for c in shows if c.get("itemType") == "ashd" and "stats" in c)
            self.assertEqual(shield["stats"], [{"stat": "allResist", "gte": 25}], path.name)
            self.assertLessEqual(shield["stats"][0]["gte"], maximum)

    def test_every_filter_shows_quest_items(self):
        # #3792: D2R drops these as unique (Wirt's Leg as normal). The lists of cheap uniques and the plain base rules hid them.
        excel = Path(__file__).resolve().parents[2] / "files/data/global/excel"
        with (excel / "weapons.txt").open(encoding="latin-1") as stream:
            quest = {r["code"] for r in csv.DictReader(stream, delimiter="\t") if r["quest"] not in ("", "0")} | {"leg"}
        self.assertLessEqual({"msf", "qf1", "hfh"}, quest)
        for path in PROFILES.glob("pd2r-*.json"):
            blocks = [(a, b) for r in json.loads(path.read_text(encoding="utf-8"))["rules"] for a, b in r.items()]
            for code in quest:
                for rarity in ("normal", "unique"):
                    item = {"code": code, "rarity": rarity, "tier": "normal"}  # Pyre's tier for a base that is its own normcode
                    first = next((a, b["ruleName"]) for a, b in blocks if b["conditions"].keys() <= item.keys()
                                 and all(item[k] == v or item[k] in v for k, v in b["conditions"].items()))
                    self.assertEqual(first[0], "show", (path.name, code, rarity, first[1]))

    def test_every_filter_shows_the_uber_boss_uniques(self):
        # #4093: Diablo Clone and Rathma drop these at 1 in 200, and with rarity 0 nothing else does. Three filters hid six of them.
        excel = Path(__file__).resolve().parents[2] / "files/data/global/excel"
        with (excel / "uniqueitems.txt").open(encoding="latin-1") as stream:
            boss = {r["code"] for r in csv.DictReader(stream, delimiter="\t") if (r["rarity"], r["lvl"]) == ("0", "131")}
        self.assertEqual(boss, {"7bs", "7qr", "ram", "rar", "rbe", "uh9", "utb", "uth"})
        for path in PROFILES.glob("pd2r-*.json"):
            blocks = [(a, b) for r in json.loads(path.read_text(encoding="utf-8"))["rules"] for a, b in r.items()]
            for code in boss - {"ram"}:  # The Third Eye goes by the rule for unique amulets
                action, block = next((a, b) for a, b in blocks if b["conditions"].keys() <= {"code", "rarity"}
                                     and code in b["conditions"].get("code", [code]) and b["conditions"].get("rarity", "unique") == "unique")
                self.assertEqual((action, block.get("minimapIcon", {}).get("size")), ("show", 24), (path.name, code, block["ruleName"]))

    def test_light_beams_follow_icon_tiers(self):
        # Beams ride on the icon tier (24 chase, 18 high, 10 notable); Good tier and hides stay beamless.
        sizes = {24: (63, 610), 18: (51, 455), 10: (39, 330)}
        for path in PROFILES.glob("pd2r-*.json"):
            for rule in json.loads(path.read_text(encoding="utf-8"))["rules"]:
                (action, block), = rule.items()
                beam, icon = block.get("lightBeam"), block.get("minimapIcon")
                self.assertNotIn("continue", block, path.name)
                if action == "show" and icon and icon["size"] in sizes:
                    self.assertRegex(beam["color"], r"^RGBA\(\d+, \d+, \d+, 1\)$", block["ruleName"])
                    self.assertEqual((beam["width"], beam["height"]), sizes[icon["size"]], block["ruleName"])
                else:
                    self.assertIsNone(beam, f"{path.name}: {block['ruleName']}")

    def test_quivers_follow_the_rare_and_magic_gear_rules(self):
        # #3781: Pyre reads a tier from normcode, ubercode and ultracode, which misc.txt lacks, so no tier rule matches a quiver
        # and the misc group's "Hide" took them all. The second and third quiver are the exceptional and elite ones.
        tiers = {"aqv": "normal", "aqv2": "exceptional", "aqv3": "elite", "cqv": "normal", "cqv2": "exceptional", "cqv3": "elite"}
        for path in PROFILES.glob("pd2r-*.json"):
            rules = json.loads(path.read_text(encoding="utf-8"))["rules"]
            for rarity in ("rare", "magic"):
                gear = {b["conditions"]["tier"]: a for r in rules for a, b in r.items()
                        if b["conditions"].keys() == {"rarity", "tier"} and b["conditions"]["rarity"] == rarity}
                for code, tier in tiers.items():
                    first = next(a for r in rules for a, b in r.items() if b["conditions"].keys() <= {"code", "rarity"}
                                 and code in b["conditions"].get("code", [code]) and b["conditions"].get("rarity", rarity) == rarity)
                    self.assertEqual(first, gear[tier], (path.name, rarity, code))

    def test_visible_skill_roll_priority(self):
        for profile in ("ultra-strict", "endgame"):
            path = PROFILES / f"pd2r-{profile}.json"
            rules = json.loads(path.read_text(encoding="utf-8"))["rules"]
            shows = [r.get("show", {}).get("conditions", {}) for r in rules]
            eth = next(i for i, c in enumerate(shows) if c.get("tier") == "elite"
                       and c.get("ethereal") and "sockets" not in c and "itemType" not in c)
            merc = next(i for i, c in enumerate(shows) if c.get("ethereal")
                        and "spea" in c.get("itemType", []) and c.get("sockets") == {"eq": 4})
            self.assertLess(merc, eth)
            for stat, layer, example in ((107, "skill", 84), (188, "tab", 2)):
                with self.subTest(profile=profile, stat=stat):
                    # +3 also satisfies the +2 threshold, so the show must win first.
                    hits = [(i, action, c, test) for i, rule in enumerate(rules)
                            for action, block in rule.items() for c in [block.get("conditions", {})]
                            for test in c.get("stats", []) if example in test.get(layer, [])
                            and test.get("id") == stat]
                    self.assertEqual([(a, t["gte"]) for _, a, _, t in hits], [("show", 3), ("hide", 2)])
                    high, low = hits
                    self.assertNotIn("ethereal", high[2])
                    self.assertIs(low[2].get("ethereal"), False)
                    self.assertLess(low[0], merc)
                    if stat == 188:
                        for _, _, conditions, _ in hits:
                            self.assertIn("aspe", conditions["itemType"])

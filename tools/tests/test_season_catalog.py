"""Season Challenges (#3506): the fact-key registry against the committed tables and plugin sets, and the season
catalog's edit -> validate -> preview -> pin workflow across two revisions."""
import copy
import json
import re
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import season_catalog as sc  # noqa: E402

AREA = (ROOT / "plugin/core-events/maps/native_area.h").read_text("utf-8")
COMBAT = (ROOT / "plugin/common/combat_stats.h").read_text("utf-8")
LAN = (ROOT / "plugin/core-rules/lan_progress.cpp").read_text("utf-8")


def ints(text: str) -> set[int]:
    return {int(n) for n in re.findall(r"\d+", text)}


def material(group: str) -> set[int]:
    return ints(re.search(rf"MaterialBosses{group}\[\] = \{{([^}}]+)\}};", AREA).group(1))


# The epic's proposed objectives (design fixtures, not launch content). Labels name the activity; a count is on
# the row (value / target), never repeated in the name; level and tier numbers stay.
UBERS = ["ubertristram", "dclone", "rathma", "lucion", "colossalancients"]
SOLO_NAMES = {"dclone": "Diablo Clone", "colossalancients": "Colossal Ancients"}  # visible names, not keys
R1 = {
    "schema": 1, "season": "alpha-s1", "revision": 1, "title": "Alpha Season 1",
    "objectives": [
        {"id": "reach-80", "label": "Reach level 80", "goal": {"kind": "reach", "facts": ["level"], "target": 80}},
        {"id": "hell-baal", "label": "Kill Hell Baal", "goal": {"kind": "each", "facts": ["kill:544@hell"]}},
        {"id": "tier1-bosses", "label": "Kill every Tier 1 map boss", "goal": {"kind": "each", "facts": ["group:tier1"]}},
        {"id": "tier2-bosses", "label": "Kill every Tier 2 map boss", "goal": {"kind": "each", "facts": ["group:tier2"]}},
        {"id": "tier3-bosses", "label": "Kill every Tier 3 map boss", "goal": {"kind": "each", "facts": ["group:tier3"]}},
        {"id": "map-bosses-100", "label": "Kill map bosses",
         "goal": {"kind": "total", "target": 100,
                  "facts": ["group:tier1", "group:tier2", "group:tier3", "group:dungeon", "group:unique", "group:outervoid"]}},
        *[{"id": f"solo-{u}-10", "label": f"Clear {SOLO_NAMES.get(u, u)} solo",
           "goal": {"kind": "total", "facts": [f"clear:{u}"], "target": 10}} for u in UBERS],
        {"id": "solo-every-uber", "label": "Clear each Uber encounter solo", "goal": {"kind": "each", "facts": ["group:uber"]}},
    ],
    "milestones": [{"id": f"milestone-{n}", "label": f"{n} objectives", "objectives": n, "reward": None}
                   for n in (3, 6, 9, 12)],
}


def facts(mode: str, values: dict[str, int], season: str = "alpha-s1") -> dict:
    return sc.read_facts(sc.write_facts(season, mode, values))


SOFT = {"level": 85, "kill:544@hell": 1, "kill:910": 3, "clear:dclone": 6, "corrupt:map": 4}
HARD = {"level": 72, "kill:910": 2, "clear:dclone": 4, "corrupt:map": 3}


PANEL_PIN = {  # pinned, then parsed by plugin/tests/challenge_panel_check.cpp (PinnedInstruction): a title and its
    # distinct authored instruction, and one objective without one (the panel's worded fallback)
    "schema": 1, "season": "alpha-s1", "revision": 3, "title": "Alpha Season 1",
    "objectives": [
        {"id": "solo-dclone-10", "label": "Clear dclone solo 10 times",
         "instruction": "Kill Diablo Clone alone in the Pandemonium Fortress",
         "goal": {"kind": "total", "facts": ["clear:dclone"], "target": 10}},
        {"id": "tier1-bosses", "label": "Kill every Tier 1 map boss",
         "instruction": "Kill each Tier 1 map boss once on Hell",
         "goal": {"kind": "each", "facts": ["kill:910", "kill:878"]}},
        {"id": "hell-baal", "label": "Kill Hell Baal", "goal": {"kind": "each", "facts": ["kill:544@hell"]}}],
    "milestones": []}


class RegistryTest(unittest.TestCase):
    rows = sc.build_keys()

    def group(self, name):
        return [r for r in self.rows if r["group"] == name]

    def test_committed_registry_is_current(self):
        self.assertEqual(sc.REGISTRY.read_bytes().decode("utf-8").replace("\r\n", "\n"), sc.keys_text(self.rows))  # CRLF checkouts

    def test_plugin_emits_every_kill_key(self):
        self.assertEqual(sc.EMITTED.read_bytes().decode("utf-8").replace("\r\n", "\n"), sc.emitted_text(self.rows))
        self.assertEqual(sc.HOW.read_bytes().decode("utf-8").replace("\r\n", "\n"), sc.how_text(self.rows))
        self.assertEqual(sc.emitted(), {r["key"] for r in self.rows if r["key"].startswith(("kill:", "clear:"))} | {"level"})

    def test_committed_keys_name_real_rows_of_their_tier(self):
        # Reads the committed registry, not build_keys(): a hand edit or a table change that moves a row fails here.
        monstats = [r["Id"] for r in sc._rows(sc.EXCEL / "monstats.txt") if r["Id"] != "Expansion"]
        types = {r["code"]: r["type"] for r in sc._rows(sc.EXCEL / "misc.txt") if re.fullmatch(r"m\d\d", r["code"])}
        want = {"tier1": "t1m", "tier2": "t2m", "tier3": "t3m", "dungeon": "t4m", "unique": "t5m"}
        for r in sc.load_registry():
            if not r["key"].startswith("kill:"):
                continue
            with self.subTest(r["key"]):
                self.assertEqual(r["key"].split("@")[0], f"kill:{r['row']}")
                self.assertEqual(monstats[int(r["row"])], r["monster"])
                if r["group"] in want:
                    self.assertEqual(types[r["map"][:3]], want[r["group"]])
                elif r["group"] == "outervoid":
                    self.assertIn(types[r["map"][:3]], ("t5m",))

    def test_keys_are_unique_and_well_formed(self):
        keys = [r["key"] for r in self.rows]
        self.assertEqual(len(keys), len(set(keys)))
        for k in keys:
            self.assertRegex(k, sc.KEY)
        self.assertIn("kill:544@hell", keys)  # Hell Baal: baalcrab is row 544
        self.assertIn("level", keys)

    def test_thirty_tier_bosses(self):
        for tier in ("tier1", "tier2", "tier3"):
            self.assertEqual(len(self.group(tier)), 10, tier)
        rows = {int(r["row"]) for t in ("tier1", "tier2", "tier3") for r in self.group(t)}
        self.assertEqual(len(rows), 30)
        listed = ints(re.search(r"tierBosses\[\] = \{([^}]+)\}", COMBAT).group(1))
        self.assertEqual(rows - listed, {770, 1209})  # griswoldmap and KyovoshadBoss are beyond PD2's credited set
        self.assertLessEqual(listed, rows)
        self.assertEqual({int(r["row"]) for r in self.group("tier1")}, material("A"))
        self.assertEqual({int(r["row"]) for r in self.group("tier2")}, material("B"))

    def test_bosses_sit_on_their_maps_levels(self):
        swaps = {(int(lv), int(boss)) for lv, boss in re.findall(r"\{(\d+), \w+, (\d+)\}", AREA)}
        swaps |= {(212, int(b)) for b in re.findall(r"\{ImperialBossRoom, \w+, (\d+)\}", AREA)}
        ds1 = {(208, 1139), (209, 1138)}  # Skovos and Demon Road: their DS1s place the boss by name
        maps = {r["code"]: int(r["len"]) for r in sc._rows(sc.EXCEL / "misc.txt") if re.fullmatch(r"m\d\d", r["code"])}
        multi = {int(e): ints(more) for e, more in re.findall(r"\{(\d+), \{([\d, ]+)\}\}", AREA)}
        for r in [r for g in ("tier1", "tier2", "tier3", "dungeon", "unique") for r in self.group(g)]:
            with self.subTest(r["monster"]):
                levels = ints(" ".join(x.split(" ")[0] for x in r["levels"].split(",")))
                entry = maps[r["map"].split(" ")[0]]
                self.assertLessEqual(levels, {entry} | multi.get(entry, set()))
                for lv in levels:
                    self.assertIn((lv, int(r["row"])), swaps | ds1)

    def test_dungeon_and_outer_void(self):
        self.assertEqual({int(r["row"]) for r in self.group("dungeon")}, material("D"))
        void = self.group("outervoid")
        self.assertEqual({int(r["row"]) for r in void}, material("A") | material("B") | material("C"))
        self.assertTrue(all(r["key"].endswith("@201") for r in void))

    def test_unique_maps_have_their_bosses(self):
        names = {r["monster"] for r in self.group("unique")}
        self.assertLessEqual({"DjinnLightBoss", "DjinnDarkBoss", "NaKrulBoss", "ZharTheMad", "WarlordOfBlood",
                              "Rakanoth", "Iskatu", "ImperialPalaceBoss", "ImperialPalaceMiniBoss", "CityofUrehBoss"},
                             names)
        self.assertEqual({r["map"][:3] for r in self.group("unique")} | {"m37"},
                         {f"m{n}" for n in range(33, 41)})

    def test_five_uber_encounters_and_their_completers(self):
        ubers = {r["key"]: r for r in self.group("uber")}
        self.assertEqual(set(ubers), {f"clear:{u}" for u in UBERS})
        credited = ints(re.search(r"auto BossCounter.*?default:", LAN, re.S).group(0)) - {0x55425247}
        for key in ("clear:ubertristram", "clear:dclone", "clear:rathma", "clear:lucion"):
            self.assertLessEqual(ints(ubers[key]["row"]), credited, key)
        self.assertEqual(ubers["clear:colossalancients"]["monster"], "colossal1,colossal2,colossal3")


class WorkflowTest(unittest.TestCase):
    def setUp(self):
        self.registry = sc.load_registry()
        # A new event type is one adapter: its registry row. No catalog, sync or UI code changes.
        self.with_corruption = self.registry + [{"key": "corrupt:map", "group": "corruption", "merge": "sum"}]

    def problems(self, catalog, registry=None):
        return sc.validate(catalog, self.registry if registry is None else registry)[0]

    def revision2(self):
        r2 = copy.deepcopy(R1)
        r2["revision"] = 2
        obj = r2["objectives"]
        del obj[[o["id"] for o in obj].index("tier3-bosses")]                     # remove
        obj.insert(0, obj.pop([o["id"] for o in obj].index("hell-baal")))         # reorder
        obj[[o["id"] for o in obj].index("reach-80")]["goal"]["target"] = 90       # retune
        obj[[o["id"] for o in obj].index("reach-80")]["label"] = "Reach level 90"
        obj.append({"id": "corrupt-5-maps", "label": "Corrupt 5 maps",           # add (synthetic event type)
                    "goal": {"kind": "total", "facts": ["corrupt:map"], "target": 5}})
        return r2

    def test_example_catalog_validates(self):
        self.assertEqual(self.problems(R1), [])
        _, resolved = sc.validate(R1, self.registry)
        self.assertEqual(len(resolved["objectives"]), 12)
        self.assertEqual(len(resolved["objectives"][2]["goal"]["facts"]), 10)

    def test_two_revisions_edit_validate_preview_pin(self):
        r2 = self.revision2()
        self.assertTrue(any("unsupported fact 'corrupt:map'" in p for p in self.problems(r2)))  # no adapter yet
        self.assertEqual(self.problems(r2, self.with_corruption), [])
        with tempfile.TemporaryDirectory() as tmp:
            seasons = Path(tmp)
            p1 = sc.pin(R1, seasons, self.registry)
            files = [facts("softcore", SOFT), facts("hardcore", HARD)]
            before = sc.progress(sc.load_pinned(p1), sc.merge_modes(sc.load_pinned(p1), files))
            with self.assertRaisesRegex(ValueError, "new revision"):
                sc.pin(R1, seasons, self.registry)
            p2 = sc.pin(r2, seasons, self.with_corruption)
            self.assertEqual(sc.verify(seasons), [])

            new = sc.load_pinned(p2)
            got = sc.progress(new, sc.merge_modes(new, files))
            ids = [o["id"] for o in got["objectives"]]
            self.assertEqual(ids[0], "hell-baal")
            self.assertNotIn("tier3-bosses", ids)
            self.assertEqual(ids[-1], "corrupt-5-maps")
            by = {o["id"]: o for o in got["objectives"]}
            self.assertEqual((by["reach-80"]["value"], by["reach-80"]["target"]), (85, 90))  # level: highest mode
            self.assertTrue(by["corrupt-5-maps"]["done"])            # 4 + 3: counts add across modes
            self.assertEqual(by["solo-dclone-10"]["value"], 10)      # 6 + 4
            self.assertEqual(by["tier1-bosses"]["value"], 1)          # named entry counts once (both modes killed it)
            self.assertEqual(by["map-bosses-100"]["value"], 5)        # repeats add: 3 + 2
            self.assertEqual(by["solo-every-uber"]["value"], 1)

            # The frozen season stays reproducible: same bytes, same result, whatever the registry does next
            old = sc.load_pinned(p1)
            self.assertEqual(sc.progress(old, sc.merge_modes(old, files)), before)
            self.assertEqual({o["id"]: o["done"] for o in before["objectives"]}["reach-80"], True)
            with self.assertRaisesRegex(ValueError, "already|new revision"):
                sc.pin(dict(r2, revision=1), seasons, self.with_corruption)
            p1.write_bytes(p1.read_bytes().replace(b'"target": 80', b'"target": 81'))
            self.assertEqual(sc.verify(seasons), ["alpha-s1 r1: missing or changed since it was pinned"])

    def test_rejects(self):
        def bad(change):
            c = copy.deepcopy(R1)
            change(c)
            return " | ".join(self.problems(c))
        self.assertIn("duplicate id 'hell-baal'", bad(lambda c: c["objectives"].append(copy.deepcopy(c["objectives"][1]))))
        self.assertIn("unsupported fact 'kill:1'", bad(lambda c: c["objectives"][1]["goal"].update(facts=["kill:1"])))
        self.assertIn("unsupported group", bad(lambda c: c["objectives"][2]["goal"].update(facts=["group:tier9"])))
        self.assertIn("target must be", bad(lambda c: c["objectives"][5]["goal"].update(target=0)))
        self.assertIn("target must be", bad(lambda c: c["objectives"][5]["goal"].update(target="100")))
        self.assertIn("more than the 10", bad(lambda c: c["objectives"][2]["goal"].update(target=11)))
        self.assertIn("99 or less", bad(lambda c: c["objectives"][0]["goal"].update(target=100)))
        self.assertIn("merge by max", bad(lambda c: c["objectives"][0]["goal"].update(facts=["clear:dclone"])))
        self.assertIn("goal kind must be", bad(lambda c: c["objectives"][0]["goal"].update(kind="sum")))
        self.assertIn("selected twice", bad(lambda c: c["objectives"][2]["goal"].update(facts=["group:tier1", "kill:910"])))
        self.assertIn("must grow", bad(lambda c: c["milestones"][1].update(objectives=3)))
        self.assertIn("at most 12", bad(lambda c: c["milestones"][3].update(objectives=13)))
        self.assertIn("lower-case id", bad(lambda c: c["objectives"][0].update(id="Reach 80")))
        self.assertIn("revision must be", bad(lambda c: c.update(revision=0)))
        self.assertIn("unknown goal fields: tagret", bad(lambda c: c["objectives"][5]["goal"].update(tagret=5)))
        self.assertIn("unknown goal fields: merge", bad(lambda c: c["objectives"][5]["goal"].update(merge={})))
        self.assertIn("unknown fields: note", bad(lambda c: c["objectives"][0].update(note="x")))
        self.assertIn("unknown fields: rewrad", bad(lambda c: c["milestones"][0].update(rewrad="halo")))
        self.assertIn("goal must be an object", bad(lambda c: c["objectives"][0].update(goal=[1])))
        self.assertIn("goal must be an object", bad(lambda c: c["objectives"][0].pop("goal")))
        self.assertIn("unknown catalog fields: extra", bad(lambda c: c.update(extra=1)))
        with tempfile.TemporaryDirectory() as tmp, self.assertRaisesRegex(ValueError, "duplicate id"):
            c = copy.deepcopy(R1)
            c["objectives"].append(copy.deepcopy(c["objectives"][0]))
            sc.pin(c, Path(tmp), self.registry)


class FactsFileTest(unittest.TestCase):
    def test_round_trip_and_format(self):
        text = sc.write_facts("alpha-s1", "softcore", {"level": 85, "kill:910": 3})
        self.assertEqual(text, "pd2r-challenge-facts 1\nseason alpha-s1\nmode softcore\nkill:910 3\nlevel 85\n")
        self.assertEqual(sc.read_facts(text)["facts"], {"kill:910": 3, "level": 85})

    def test_malformed_and_oversized_files_are_refused(self):
        good = sc.write_facts("alpha-s1", "hardcore", {"level": 1})
        for text in (good.replace("mode hardcore", "mode standard"), good.replace("level 1", "level -1"),
                     good + "level 2\n", "pd2r-challenge-facts 2\n" + good.split("\n", 1)[1],
                     good + "x" * sc.FACTS_CAP):
            with self.subTest(text[:40]), self.assertRaises(ValueError):
                sc.read_facts(text)

    def test_counts_only_grow(self):
        self.assertEqual(sc.grow({"kill:910": 3, "level": 80}, {"kill:910": 4, "level": 80}), [])
        self.assertEqual(sc.grow({"kill:910": 3, "clear:dclone": 1}, {"kill:910": 2}), ["clear:dclone", "kill:910"])

    def test_merge_refuses_another_season_and_two_files_of_one_mode(self):
        _, resolved = sc.validate(R1, sc.load_registry())
        with self.assertRaisesRegex(ValueError, "season"):
            sc.merge_modes(resolved, [facts("softcore", {"level": 1}, season="alpha-s0")])
        with self.assertRaisesRegex(ValueError, "per mode"):
            sc.merge_modes(resolved, [facts("softcore", {"level": 1}), facts("softcore", {"level": 2})])



class Instructions(unittest.TestCase):
    """The optional authored how-to (#3495): one bounded line that survives validation and the pin."""

    def setUp(self):
        self.registry = sc.load_registry()

    def test_pin_keeps_it_and_the_panel_check_parses_those_bytes(self):
        with tempfile.TemporaryDirectory() as tmp:
            data = sc.pin(PANEL_PIN, Path(tmp), self.registry).read_bytes()
            self.assertEqual(sc.verify(Path(tmp)), [])
        resolved = json.loads(data)
        self.assertEqual(resolved["objectives"][0]["instruction"], "Kill Diablo Clone alone in the Pandemonium Fortress")
        self.assertNotEqual(resolved["objectives"][0]["instruction"], resolved["objectives"][0]["label"])
        self.assertNotIn("instruction", resolved["objectives"][2])
        check = (ROOT / "plugin/tests/challenge_panel_check.cpp").read_text("utf-8")
        literal = re.search(r'PinnedInstruction\[\] = R"\((.*?)\)";', check, re.S).group(1)
        self.assertEqual(literal.encode("utf-8"), data, "the C++ check parses exactly what the pin writes")

    def test_old_catalogs_keep_their_bytes(self):
        problems, resolved = sc.validate(R1, self.registry)
        self.assertEqual(problems, [])
        self.assertFalse(any("instruction" in o for o in resolved["objectives"]))

    def test_bounded_one_line(self):
        base = json.loads(json.dumps(PANEL_PIN))
        for bad in ("", "  ", "x" * (sc.INSTRUCTION_MAX + 1), "two\nlines", 5, None):
            base["objectives"][0]["instruction"] = bad
            problems, _ = sc.validate(base, self.registry)
            self.assertTrue(any("instruction" in p for p in problems), repr(bad))
        base["objectives"][0]["instruction"] = "x" * sc.INSTRUCTION_MAX
        self.assertEqual(sc.validate(base, self.registry)[0], [])
        with open(ROOT / "plugin/core-rules/alpha/challenge_panel.h", encoding="utf-8") as f:
            self.assertIn(f"InstructionMax = {sc.INSTRUCTION_MAX};", f.read())


if __name__ == "__main__":
    unittest.main()

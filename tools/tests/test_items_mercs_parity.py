"""#3608: PD2 S14's mercenary pool, corrupted-item cube refusals, runeword shadowing and gamble bases."""
import itertools
import unittest

import data_tables

# PD2 S14 hireling.txt's offers, the same on all three difficulties ("Slow Movement" is our "Slow Missiles")
ROGUE = ("Slow Missiles", "Merc Magic Arrow", "Strafe", "Dodge", "Evade")
ACT2 = [("Thorns", "Jab"), ("Defiance", "Jab"), ("Blessed Aim", "Jab")]
OFFERS = {
    "0": {
        "1": [("Inner Sight", "Fire Arrow", "Dodge", "Evade"), ("Inner Sight", "Cold Arrow", "Dodge", "Evade"), ROGUE],
        "2": ACT2,
        "3": [("Inferno", "Fire Ball"), ("Glacial Spike", "Chilling Armor", "Ice Blast"),
              ("Charged Bolt", "Lightning", "Static Field")],
        "4": [("Inner Sight", "Fire Arrow"), ("Inner Sight", "Cold Arrow")],
        "5": [("Bash", "Concentrate")] * 2,
    },
    "100": {
        "1": [("Vigor", "Merc Fire Arrow", "Exploding Arrow", "Dodge", "Evade"),
              ("Meditation", "Merc Cold Arrow", "Freezing Arrow", "Dodge", "Evade"), ROGUE],
        "2": ACT2,
        "3": [("Cleansing", "A3 Merc Fire Ball", "A3 Mastery Fire", "A3 Merc Meteor"),
              ("Prayer", "A3 Merc Ice Blast", "A3 Mastery Cold", "A3 Merc Blizzard"),
              ("Holy Shock", "A3 Merc Lightning", "A3 Mastery Ltng", "Merc Static Field")],
        "4": [("A4 AmpDmg", "Bone Spear", "Bone Armor", "Teeth", "A4 Mastery", "CurMas"),
              ("Sanctuary", "Holy Bolt", "Holy Light", "Fist of the Heavens", "A4 Mastery")],
        "5": [("Might", "Concentrate", "Bash"), ("Battle Orders", "Battle Cry", "MonWhirlwind")],
    },
}

GAMBLE = set((
    "amu rin hax axe 2ax mpi wax lax bax btx gax gix mac mst fla whm mau gma ssd scm sbr flc crs bsd lsd wsd 2hs clm "
    "gis bsw flb gsd spr tri brn spt pik bar vou scy pax hal wsc sbw hbw lbw cbw sbb lbb swb lwb lxb mxb hxb rxb cap "
    "skp hlm fhl ghm crn msk qui lea hla stu rng scl chn brs spl plt fld gth ful aar ltp buc sml lrg kit tow gts lgl "
    "vgl mgl tgl hgl lbt vbt mbt tbt hbt lbl vbl mbl tbl hbl bhm bsh spk tkf tax bkf bal jav pil ssp glv tsp ci0 ci1 "
    "aqv cqv").split())


def skills(row):
    return tuple(row[f"Skill{n}"] for n in range(1, 7) if row[f"Skill{n}"])


class ItemsMercsParity(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)

    def test_hire_pool_is_pd2s(self):
        rows = data_tables.rows("hireling")
        got = {(r["Version"], r["Act"], r["Difficulty"], r["Id"], skills(r)) for r in rows if r["Act"] in tuple("12345")}
        want = [(v, act, d, s) for v, acts in OFFERS.items() for act, offers in acts.items()
                for d in "123" for s in offers]
        self.assertEqual(sorted((v, a, d, s) for v, a, d, _, s in got), sorted(want))
        # the unhireable rows stay, so a saved mercenary still loads by id
        self.assertLessEqual({str(i) for i in range(30, 39)}, {r["Id"] for r in rows})

    def test_every_hireling_is_a_mercenary_to_the_game(self):
        # #3865: D2R's test (0x3af240) reads the Act of the first row with the unit's class and version, and 0 means no
        first = {}
        for r in data_tables.rows("hireling"):
            if r["Class"]:
                first.setdefault((r["Version"], r["Class"]), r["Act"])
        self.assertEqual({k for k, act in first.items() if act in ("", "0")}, set())

    def test_every_hireling_has_a_vendor(self):
        # #3865: the load of a saved mercenary looks up the vendor of its row's Seller (0x53be5c) and stops the game without
        # one. The rows that are not for hire (ids 30 to 38) keep D2R's: Greiz and Qual-Kehk.
        sellers = {}
        for r in data_tables.rows("hireling"):
            if r["Class"]:
                sellers.setdefault(r["Class"], set()).add(r["Seller"])
                if r["Id"] in {str(i) for i in range(30, 39)}:
                    self.assertEqual((r["Act"], r["Seller"]), ("6", "198" if int(r["Id"]) < 36 else "515"), r["Id"])
        self.assertTrue(all(len(s) == 1 and s != {"0"} and s != {""} for s in sellers.values()), sellers)

    def test_barbarian_names_lead_to_act_5(self):
        # #3865: D2R's name lookup (0x396790) returns the Act of the first row with the version and the name range.
        # The Frenzy Barbarian (Act 6) shares MercX101 to MercX167 with the Act 5 Barbarian, whose rows must come first.
        acts = [r["Act"] for r in data_tables.rows("hireling") if (r["Version"], r["NameFirst"]) == ("100", "MercX101")]
        self.assertEqual(acts[0], "5")

    def test_act2_hire_labels_name_the_aura(self):
        ids = {r["skill"]: r["*Id"] for r in data_tables.rows("skills")}
        for r in data_tables.rows("hireling"):
            if r["Act"] == "2":
                self.assertEqual(r["HireDesc"], "skillname" + ids[skills(r)[0]], (r["Version"], r["Id"]))

    def test_act5_hire_labels_tell_the_two_barbarians_apart(self):  # #3767: PD2's labels are Might and Whirlwind
        ids = {r["skill"]: r["*Id"] for r in data_tables.rows("skills")}
        label = {"Might": ids["Might"], "Battle Orders": ids["Whirlwind"]}
        for r in data_tables.rows("hireling"):
            if (r["Version"], r["Act"]) == ("100", "5"):
                self.assertEqual(r["HireDesc"], "skillname" + label[skills(r)[0]], r["Id"])

    def test_no_ungated_twin_of_a_corruption_gated_recipe(self):
        """A recipe refused by op 18 (corrupted) falls through to the next matching row."""
        rows = [r for r in data_tables.rows("cubemain") if r["enabled"] == "1"]

        def first(r):
            return r["input 1"].strip('"')

        def gated(r):
            return (r["op"], r["param"]) == ("18", "414")

        anything = {first(r) for r in rows if gated(r) and first(r).startswith("any,")}
        self.assertEqual(anything, {"any,mag", "any,rar", "any,rar,nos"})
        self.assertEqual([r["description"] for r in rows
                          if first(r) in anything and not gated(r) and r["op"] != "30"], [])

    def test_stacked_map_gem_block_precedes_the_reroll(self):
        """An op 30 row only counts up to the row the cube search found (core-events cube_ops.cpp)."""
        order = [r["description"] for r in data_tables.rows("cubemain")]
        self.assertLess(order.index("BLOCK 3 perfect gems + 1 magic map -> CREATES DUPLICATES due to stackable maps"),
                        order.index("3 perfect gems + 1 magic item -> magic item"))

    def test_no_runeword_shadows_another(self):
        types = {r["Code"]: r for r in data_tables.rows("itemtypes") if r["Code"]}

        def closure(code, seen):
            if code in types and code not in seen:
                seen.add(code)
                closure(types[code]["Equiv1"], seen)
                closure(types[code]["Equiv2"], seen)
            return seen

        bases = {r["code"]: closure(r["type"], set()) | closure(r.get("type2", ""), set())
                 for t in ("weapons", "armor", "misc") for r in data_tables.rows(t) if r["code"]}
        words = []
        for r in data_tables.rows("runes"):
            if r["complete"] == "1":
                allow = {r[f"itype{n}"] for n in range(1, 7)} - {""}
                deny = {r[f"etype{n}"] for n in range(1, 4)} - {""}
                words.append((r["Name"], [r[f"Rune{n}"] for n in range(1, 7) if r[f"Rune{n}"]],
                              {c for c, t in bases.items() if t & allow and not t & deny}))
        shadows = [(a[0], b[0]) for a, b in itertools.combinations(words, 2) if a[1] == b[1] and a[2] & b[2]]
        self.assertEqual(shadows, [("Runeword17", "Runeword17")])  # PD2's two Crescent Moon rows, on javelins
        self.assertIn("Hustle", [w[0] for w in words])

    def test_the_warlock_expansions_runewords_are_complete(self):  # #3733: PD2 has blank rows under two of the names
        words = {r["*Rune Name"]: r for r in data_tables.rows("runes") if r["complete"] == "1"}
        self.assertLessEqual({"Authority", "Void", "Coven", "Vigilance", "Ritual"}, set(words))
        skills = {r["skill"] for r in data_tables.rows("skills")}
        for name, base, runes in (("Authority", "tors", "r15 r13 r08"), ("Void", "knif", "r10 r33 r24")):
            row = words[name]
            self.assertEqual((row["itype1"], " ".join(row[f"Rune{n}"] for n in range(1, 7)).strip()), (base, runes), name)
            for n in range(1, 8):
                if row[f"T1Code{n}"] in ("gethit-skill", "hit-skill", "oskill", "charged"):
                    self.assertIn(row[f"T1Param{n}"], skills, name)
        # Void needs a dagger with three sockets
        self.assertTrue([r for r in data_tables.rows("weapons") if r["type"] == "knif" and r["gemsockets"] == "3"])

    def test_gamble_bases_are_pd2s(self):
        self.assertEqual({r["code"] for r in data_tables.rows("gamble") if r["code"]}, GAMBLE)


if __name__ == "__main__":
    unittest.main()

"""Expanded merc inventory (#1627): the itemtypes row core-rules patches in, its children, and the panels' slots."""
import re
import unittest
from pathlib import Path

import data_tables
from test_pause_loot_filter import load, widgets

ROOT = Path(__file__).resolve().parents[2]
LAYOUTS = ROOT / "files/data/global/ui/layouts"
NEW_SLOTS = {"slot_neck", "slot_right_hand", "slot_left_hand", "slot_gloves", "slot_belt", "slot_feet"}


def slot_names(text):
    return set(re.findall(r'"type": "InventorySlotWidget", "name": "(\w+)"', text))


class MercInventory(unittest.TestCase):
    def test_merc_gear_row_and_children(self):
        data_tables.need(self)
        header = (ROOT / "plugin/common/pd2_engine.h").read_text(encoding="utf-8")
        row = int(re.search(r"ItemTypeMercGear\s*=\s*(\d+)", header).group(1))
        # the game's type number skips the "Expansion" divider row
        types = [t for t in data_tables.rows("itemtypes") if t["ItemType"] != "Expansion"]
        self.assertEqual(types[row]["Code"], "merc")
        # the helm test (row 37) stays D2R's; merc replaces the tors test (row 3), so tors must sit under merc
        self.assertEqual((types[3]["Code"], types[37]["Code"]), ("tors", "helm"))
        children = {t["Code"] for t in types if "merc" in (t["Equiv1"], t["Equiv2"])}
        self.assertEqual(children, {"tors", "ring", "amul", "glov", "boot", "belt"})
        for table in ("weapons", "armor", "misc"):
            for item in data_tables.rows(table):
                self.assertNotIn("merc", (item.get("type"), item.get("type2")), item.get("code"))

    def test_a2_merc_weapons_reach_sppl(self):
        # monstats act2hire wears "sppl"; spea and pole only chain to it through pas (#1730)
        data_tables.need(self)
        types = {t["Code"]: t for t in data_tables.rows("itemtypes") if t["Code"]}
        self.assertEqual(types["pas"]["Equiv1"], "sppl")
        for code in ("spea", "pole"):
            self.assertEqual(types[code]["Equiv2"], "pas")

    def test_a1_merc_wields_crossbows_and_quivers(self):
        # roguehire wore only "bow" (left "none"); "miss" covers bow and xbow (#1779)
        data_tables.need(self)
        rogue = next(m for m in data_tables.rows("monstats") if m["Id"] == "roguehire")
        self.assertEqual((rogue["rightArmItemType"], rogue["leftArmItemType"]), ("miss", "misl"))

    def test_merc_weapon_types_match_pd2(self):
        # PD2's mercenary equip check (#1990): each hireling's arm types, resolved down the Equiv chain
        data_tables.need(self)
        types = {t["Code"]: t for t in data_tables.rows("itemtypes") if t["Code"]}

        def is_a(code, parent):
            t = types[code]
            return code == parent or any(t[c] and is_a(t[c], parent) for c in ("Equiv1", "Equiv2"))

        probe = ("swor", "mace", "wand", "scep", "orb", "axe", "hamm", "shie", "ashd", "staf", "club", "spea", "head")

        def accepts(parent):
            return {c for c in probe if is_a(c, parent)}

        hire = {m["Id"]: (m["rightArmItemType"], m["leftArmItemType"]) for m in data_tables.rows("monstats") if m["Id"].startswith(("act3hire", "act4hire", "act5hire"))}
        self.assertEqual(accepts(hire["act3hire"][0]), {"swor", "mace", "wand", "scep", "orb"})
        self.assertEqual(accepts(hire["act3hire"][1]), {"shie", "ashd"})
        for h in ("act5hire1", "act5hire2"):
            self.assertEqual(accepts(hire[h][0]), {"axe", "swor", "mace", "hamm"}, h)
        self.assertEqual(hire["act5hire1"][1], hire["act5hire1"][0])
        self.assertEqual(hire["act5hire2"][1], "none")
        self.assertEqual(hire["act4hire"], ("staf", "none"))
        # the new parents add groupings only: the old ancestors stay reachable
        for code, parent in (("ashd", "shld"), ("ashd", "pala"), ("scep", "gen"), ("orb", "weap"), ("orb", "sorc"), ("scep", "rod")):
            self.assertTrue(is_a(code, parent), (code, parent))

    def test_iron_wolf_class_gear_passes_the_class_test(self):
        # #3903: D2R also compares an item's class with the merc's; core-rules lets these two rows pass for act3hire
        data_tables.need(self)
        header = (ROOT / "plugin/common/pd2_engine.h").read_text(encoding="utf-8")
        passed = {int(n) for n in re.findall(r"ItemType(?:Orb|AuricShield) = (\d+)", header)}
        types = [t for t in data_tables.rows("itemtypes") if t["ItemType"] != "Expansion"]
        self.assertEqual({types[row]["Code"] for row in passed}, {"orb", "ashd"})
        by_code = {t["Code"]: t for t in types if t["Code"]}

        def is_a(code, parent):
            t = by_code[code]
            return code == parent or any(t[c] and is_a(t[c], parent) for c in ("Equiv1", "Equiv2"))

        monsters = {m["Id"]: (n, m) for n, m in enumerate(m for m in data_tables.rows("monstats") if m["Id"] != "Expansion")}
        row, wolf = monsters["act3hire"]
        source = (ROOT / "plugin/core-rules/merc_rules.cpp").read_text(encoding="utf-8")
        self.assertEqual(int(re.search(r"ClassAct3Hire = (\d+)", source).group(1)), row)
        self.assertEqual({r["equivalentcharclass"] for r in data_tables.rows("hireling") if r["Class"] == str(row)}, {""})
        arms = (wolf["rightArmItemType"], wolf["leftArmItemType"])
        # 2hcs, the Paladin's two-handed phase blade, is a sword too: refused as two-handed
        self.assertEqual({t["Code"] for t in types if t["Class"] and any(is_a(t["Code"], a) for a in arms)}, {"orb", "ashd", "2hcs"})

    def test_class_gear_hirelings_keep_their_class(self):
        # Amazon bows and Barbarian helms read this column; the skill bonus ignores it in core-rules (#3612)
        data_tables.need(self)
        classes = {}
        for row in data_tables.rows("hireling"):
            if row["Act"]:
                classes.setdefault(row["Act"], set()).add(row["equivalentcharclass"])
        self.assertEqual((classes["1"], classes["5"]), ({"ama"}, {"bar"}))

    def test_hireling_rows_have_the_new_rects(self):
        # the server refuses a body slot whose rect is -1 (#1627)
        data_tables.need(self)
        for row in data_tables.rows("inventory"):
            if row["class"] in ("Hireling", "Hireling2"):
                for loc in ("neck", "rHand", "lHand", "belt", "feet", "gloves"):
                    self.assertNotEqual(row[f"{loc}Left"], "-1", (row["class"], loc))

    def test_controller_leaves_the_panel_from_the_end_of_each_row(self):
        # D2R moves the focus along a link only: a slot without one to the right keeps it (#3948)
        panel = load(LAYOUTS / "controller/hirelinginventorypanelhd.json")
        slots = {w["name"]: w["fields"] for w in widgets(panel) if w.get("type") == "InventorySlotWidget"}
        self.assertLessEqual(NEW_SLOTS, set(slots))
        for name in slots:
            row = [name]
            while "name" in (link := slots[row[-1]]["navigation"].get("right", {})):
                self.assertIn(link["name"], slots)
                self.assertGreater(slots[link["name"]]["rect"]["x"], slots[row[-1]]["rect"]["x"], row)
                row.append(link["name"])
            self.assertEqual(link, {"panelBoundary": True}, " > ".join(row) + " does not reach the inventory")

    def test_controller_panel_has_no_mouse_only_widgets(self):
        # D2R makes a widget as soon as this file lists it: its own controller panel has no docking bar hinge and no Advanced Stats button (#4072)
        names = {w.get("name") for w in widgets(load(LAYOUTS / "controller/hirelinginventorypanelhd.json"))}
        self.assertIn("Background", names)
        self.assertFalse(names & {"LeftHinge", "AdvancedStats"})

    def test_panels_have_the_new_slots(self):
        for name in ("hirelinginventorypanelhd.json", "hirelinginventorypanel.json", "controller/hirelinginventorypanelhd.json"):
            text = (LAYOUTS / name).read_text(encoding="utf-8")
            self.assertLessEqual(NEW_SLOTS, slot_names(text), name)
        for name in ("hirelinginventorypanelhd.json", "hirelinginventorypanel.json"):
            text = (LAYOUTS / name).read_text(encoding="utf-8")
            self.assertEqual(text.count('"isHireable": true'), 10, name)

    def test_handheld_panel_builds_on_the_controller_panel(self):
        # D2R's own handheld file builds on the mouse panel, whose new slots lie over the handheld text (#3849)
        text = (LAYOUTS / "controller/pc/handheld/hirelinginventorypanelhd.json").read_text(encoding="utf-8")
        self.assertIn('"basedOn": "Controller/HirelingInventoryPanelHD.json"', text)
        self.assertNotIn('"rect"', text)  # every position comes from the controller panel

    def test_handheld_panel_lists_every_widget(self):
        # a basedOn file only gives its fields to the widgets listed here: D2R makes no widget the file does not list (#4066)
        def tree(widget):
            return [(w["type"], w.get("name"), tree(w)) for w in widget.get("children", ())
                    if w.get("name") not in ("LeftHinge", "AdvancedStats")]  # D2R's controller panels have neither

        controller = tree(load(LAYOUTS / "controller/hirelinginventorypanelhd.json"))
        self.assertGreater(len(controller), 30)
        self.assertEqual(tree(load(LAYOUTS / "controller/pc/handheld/hirelinginventorypanelhd.json")), controller)


if __name__ == "__main__":
    unittest.main()

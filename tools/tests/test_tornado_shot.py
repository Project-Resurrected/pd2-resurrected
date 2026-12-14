"""The Amazon save byte, references and combat contract for Tornado Shot (#3429)."""
import json
import unittest

import data_tables as dt


class TornadoShot(unittest.TestCase):
    def test_slot_and_references(self):
        skills = {r["skill"]: r for r in dt.committed_rows("skills")}
        shot = skills["Guided Arrow"]  # permanent table key
        self.assertEqual([s["skill"] for s in skills.values() if s["*Id"] == "22"], ["Guided Arrow"])
        self.assertEqual((shot["charclass"], shot["reqlevel"], shot["reqskill1"]), ("ama", "24", "Strafe"))
        strafe = skills["Strafe"]
        self.assertEqual((strafe["*Id"], strafe["reqlevel"], strafe["reqskill1"]), ("26", "18", "Multiple Shot"))
        self.assertEqual(shot["skilldesc"], "guided arrow")
        old, = [d for d in dt.committed_rows("skilldesc") if d["skilldesc"] == strafe["skilldesc"]]
        self.assertEqual([old[k] for k in ("SkillPage", "SkillRow", "SkillColumn", "IconCel")], ["1", "4", "2", "40"])
        bow = {d["skilldesc"] for d in dt.committed_rows("skilldesc") if d["SkillPage"] == "1"}

        def visit(skill, ancestors):
            self.assertNotIn(skill["skill"], ancestors)
            for key in ("reqskill1", "reqskill2", "reqskill3"):
                if skill[key]:
                    previous = skills[skill[key]]
                    if skill["skilldesc"] in bow or previous["*Id"] in {"22", "26"}:
                        self.assertLess(int(previous["reqlevel"]), int(skill["reqlevel"]), skill["skill"])
                    visit(previous, ancestors | {skill["skill"]})

        for skill in skills.values():
            if skill["charclass"] == "ama":
                visit(skill, set())
        for name in ("Magic Arrow", "Merc Magic Arrow"):
            self.assertIn("skill('Guided Arrow'.blvl)", skills[name]["EDmgSymPerCalc"])
        charges = [r for r in dt.committed_rows("magicsuffix") if r["Name"] == "of Guided Arrows"]
        self.assertEqual([(r["mod1code"], r["mod1param"]) for r in charges], [("charged", "22")] * 2)
        desc, = [d for d in dt.committed_rows("skilldesc") if d["skilldesc"] == shot["skilldesc"]]
        self.assertEqual([desc[k] for k in ("SkillPage", "SkillRow", "SkillColumn", "IconCel")], ["1", "5", "2", "32"])
        self.assertEqual((desc["desccalca3"], desc["dsc3textb2"], desc["dsc3calca2"]), ("clc1", "skillname6", "par8"))
        self.assertEqual((shot["SrcDam"], desc["desccalca2"]), ("96", "75"))
        self.assertEqual(shot["calc1"], "ln34 + skill('Magic Arrow'.blvl) * par8")
        for bank in ("strings", "strings-legacy"):
            folder = dt.DATA / "local/lng" / bank
            strings = {r["Key"]: r for name in ("skills", "item-nameaffixes")
                       for r in json.loads((folder / (name + ".json")).read_bytes())}
            for key in ("str name", "str alt"):
                self.assertEqual(strings[desc[key]]["enUS"], "Tornado Shot")
            text = strings[desc["str long"]]
            self.assertIn("five", text["enUS"])
            self.assertIn("+1 primary at 10 and 20 points spent", text["enUS"])
            for locale, value in text.items():
                if locale not in ("id", "Key"):
                    self.assertIn("10", value)
                    self.assertIn("20", value)
            self.assertEqual(strings["of Guided Arrows"]["enUS"], "of Tornado Shot")

    def test_primary_thresholds(self):
        shot, = [s for s in dt.committed_rows("skills") if s["*Id"] == "22"]
        # blvl is the invested level. The engine uses integer division and ignores gear.
        self.assertEqual(shot["calc2"], "min(3,1+blvl/10)")
        for base, count in [(0, 1), (1, 1), (9, 1), (10, 2), (19, 2), (20, 3), (30, 3)]:
            self.assertEqual(min(3, 1 + base // 10), count)

    def test_missiles(self):
        rows = dt.committed_rows("missiles")
        shot, = [s for s in dt.committed_rows("skills") if s["*Id"] == "22"]
        self.assertEqual((shot["srvdofunc"], shot["cltdofunc"]), ("190", "129"))
        visual = json.loads((dt.DATA / "hd/missiles/missiles.json").read_bytes())
        for i, name in enumerate(("tornadoshot", "tornadoshotshard", "tornadoshotburst")):
            row, = [r for r in rows if r["*ID"] == str(1128 + i)]
            self.assertEqual([r["*ID"] for r in rows if r["Missile"].lower() == name], [row["*ID"]])
            self.assertEqual(row["Missile"], name)
            self.assertEqual(shot["cltmissile" + "abc"[i]], name)
            self.assertTrue(row["CelFile"])
            # Reference the installed game's visuals. No custom effect or copy of the Druid unit.
            stock = ("magicarrow", "magicarrow", "tornado")[i]
            self.assertEqual(visual[stock], ("safe_arrow", "safe_arrow", "expansion_tornado")[i])
            if i < 2:
                self.assertEqual(visual[name], visual[stock])
            else:
                # The private unit controls only lifetime. Druid Tornado still uses its own unit.
                self.assertEqual(visual[name], "tornadoshot_impact")
                unit = json.loads((dt.DATA / "hd/missiles/tornadoshot_impact.json").read_bytes())
                fx, = [c for e in unit["entities"] for c in e["components"] if c["type"] == "VfxDefinitionComponent"]
                self.assertIs(fx["hardKillOnDestroy"], True)
                self.assertEqual(fx["filename"], "data/hd/vfx/particles/missiles/expansion_tornado/vfx_druid_tornado.particles")
                self.assertFalse((dt.DATA.parent / fx["filename"]).exists())
            self.assertFalse((dt.DATA / "hd/missiles" / (visual[stock] + ".json")).exists())
            self.assertEqual(row["CelFile"], next(r["CelFile"] for r in rows if r["Missile"] == stock))
            if i < 2:
                self.assertEqual(shot["srvmissile" + "ab"[i]], name)
                self.assertEqual((row["Skill"], row["LastCollide"], row["Pierce"]), (shot["skill"], "1", ""))
            if i == 0:
                self.assertEqual((row["CollideKill"], row["NextHit"], row["pSrvDoFunc"], row["pCltDoFunc"]),
                                 ("", "", "48", "81"))
            elif i == 1:
                # Both simulations use the same flight time. Keep the hit window independent.
                self.assertEqual((row["Vel"], row["MaxVel"], row["Range"]), ("24", "24", "14"))
                self.assertEqual((row["CollideKill"], row["NextHit"], row["NextDelay"]), ("1", "1", "7"))
            else:
                # The cosmetic anchor ends before the arrows finish flying.
                self.assertEqual(row["Range"], "9")
                self.assertFalse(row["CollideType"] or row["Skill"] or shot["srvmissilec"])
                for field in ("Vel", "MaxVel", "SrcDamage", "pSrvHitFunc", "pSrvDmgFunc", "Pierce", "SubMissile1"):
                    self.assertFalse(row[field], field)

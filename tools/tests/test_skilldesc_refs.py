"""Every skills.txt `skilldesc` names an exact-case skilldesc.txt row; D2R asserts on an index it cannot resolve (#1908)."""
import json
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from tests import data_tables as dt  # noqa: E402


class SkillDescRefs(unittest.TestCase):
    def test_skills_name_existing_skilldesc_rows(self):
        dt.need(self)
        rows = {r["skilldesc"] for r in dt.rows("skilldesc")}
        bad = [(r["skill"], r["skilldesc"]) for r in dt.rows("skills") if r["skilldesc"] and r["skilldesc"] not in rows]
        self.assertEqual(bad, [])

    def test_tooltip_lines_have_a_text_in_every_language(self):  # #3760: Max Chains was empty in 12, Hex Bane showed "[PH]"
        dt.need(self)
        texts = {e["Key"]: e for f in sorted((dt.DATA / "local/lng/strings").glob("*.json"))
                 for e in json.loads(f.read_text(encoding="utf-8-sig"))}
        used = {r[f"{p}{c}{i}"] for r in dt.rows("skilldesc") for p in ("desc", "dsc2", "dsc3") for c in ("texta", "textb")
                for i in range(1, 8) if r.get(f"{p}{c}{i}")}
        bad = [(key, lang) for key in sorted(used & texts.keys()) if texts[key]["enUS"].strip()
               for lang, text in texts[key].items() if lang not in ("id", "Key") and (not text.strip() or "[PH]" in text)]
        self.assertEqual(bad, [])

    def test_katar_item_modifiers_have_off_tree_descriptions(self):
        dt.need(self)
        skills = {row["*Id"]: row for row in dt.rows("skills")}
        descriptions = {row["skilldesc"]: row for row in dt.rows("skilldesc")}
        names = {}
        for file in ("skills.json", "item-modifiers.json"):
            strings = json.loads((dt.DATA / "local/lng/strings" / file).read_bytes())
            names.update((entry["Key"], entry.get("enUS")) for entry in strings)
        for skill_id, skill_name, label in (
            ("283", "Imp Fireball", "Imp Fireball"),
            ("430", "proc_SplashDamage", "Melee Attacks Deal Splash Damage"),
        ):
            with self.subTest(skill=skill_name):
                skill = skills[skill_id]
                self.assertEqual((skill["skill"], skill["charclass"]), (skill_name, ""))
                description = descriptions.get(skill["skilldesc"])
                self.assertIsNotNone(description, f"skill {skill_id} needs an off-tree description")
                placement = ("SkillPage", "SkillRow", "SkillColumn", "ListRow")
                self.assertEqual(tuple(description[field] for field in placement), ("0", "0", "0", "-1"))
                self.assertEqual(names[description["str name"]], label)


if __name__ == "__main__":
    unittest.main()

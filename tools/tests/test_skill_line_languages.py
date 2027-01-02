"""Skill lines, skill names and monster names that say the same as one of D2R's texts have D2R's translation of it."""
import json
import re
import unittest

import data_tables

# our key -> D2R's key with the same words (D2R's line can also hold the number)
SAME_TEXT = {
    "StrFireDamage": "StrSkillFireDamagePercent", "StrMagicDamage": "StrSkillMagicDamagePercent", "StrLifeSteal": "StrSkillLifeStealRange",
    "StrHolyFireDmg": "skillname102", "StrCarrionSynergy": "Skillname232", "StrOakSynergy": "Skillname227",
    "StrSolarSynergy": "Skillname242", "StrIncVelocity": "StrSkill70", "StrManaHeal": "Eskillmanarecov",
    "StrAttackRating": "ModStr1h", "StrMPK": "ModStr5f",
    "BlinkShortDesc": "skillsd54", "LesserHydraShortDesc": "skillsd62", "skillld29_PD2": "skillld29", "skillld112_PD2": "skillld112",
    "Skillan254_PD2": "Skillname254", "skillan60_PD2": "skillname60", "UnlimitedTPSkillAlt": "skillan219",
    "DopplezonNew": "skillname28", "BonePrison": "skillname88", "StrUIDemonImp": "Imp1", "zharportal_blue": "portal",
    "UberAncient1": "Ancient Barbarian 1", "UberAncient2": "Ancient Barbarian 2", "UberAncient3": "Ancient Barbarian 3",
    "UberDiablo": "strUberDiabloTitle",
}
LABELS = ("StrFireDamage", "StrMagicDamage", "StrLifeSteal", "StrHolyFireDmg", "StrCarrionSynergy", "StrOakSynergy",
          "StrSolarSynergy", "StrIncVelocity", "StrManaHeal", "StrLeapKBDist")  # a number follows


def words(text):
    """The text without colour codes, format codes, grammar tags and punctuation."""
    return re.sub(r"ÿc.|%[-+]?\d*[a-z]|\[\w\w\]|\W", "", text).casefold()


def texts(folder):
    files = sorted((data_tables.DATA / "local/lng" / folder).glob("*.json"))
    return {e["Key"]: e for f in files if f.name != "chinese-overlay.json" for e in json.loads(f.read_text(encoding="utf-8-sig"))}


class SkillLineLanguages(unittest.TestCase):
    def test_texts_d2r_translates_are_translated(self):
        data_tables.need(self)
        hd = texts("strings")
        for folder in ("strings", "strings-legacy"):
            own = texts(folder)
            for key, source in SAME_TEXT.items():
                if key not in own and key in hd:
                    continue
                with self.subTest(folder=folder, key=key):
                    bad = [lang for lang in set(hd[key]) - {"id", "Key", "enUS"} if words(own[key][lang]) not in
                           (words(hd[source][lang]), words(own.get(source, {}).get(lang, hd[source][lang])))]
                    self.assertEqual(bad, [])
                    self.assertEqual([t for lang, t in own[key].items() if lang not in ("id", "Key") and "[" in t], [])
            radius = own["StrLeapKBDist"]  # D2R's line goes on after the number: "Knockback Radius: %d yards"
            self.assertEqual([lang for lang, text in radius.items() if lang not in ("id", "Key")
                              and not hd["StrSkillKnockbackRadius"][lang].startswith(text.strip())], [])
            for key in LABELS:
                with self.subTest(folder=folder, label=key):
                    self.assertEqual([t for lang, t in own[key].items() if lang not in ("id", "Key") and not t.endswith((": ", "："))], [])


if __name__ == "__main__":
    unittest.main()

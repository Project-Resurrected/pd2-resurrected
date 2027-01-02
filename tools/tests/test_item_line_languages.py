"""Item lines PD2 words as D2R does, under keys of their own, have D2R's translation of that line."""
import json
import re
import unittest

import data_tables

# our key -> D2R's key with the same words (D2R's line also holds the number)
SAME_LINE = {
    "ModStrColdskills": "StrSklTabItem13", "ModStrFireskills": "ModStr3i", "ModStrLightningskills": "StrSklTabItem14",
    "ModStrEnhancedDamage": "strModEnhancedDamage", "ModitemdamMagisk": "ModStrMagMastery", "ModPhysPierce": "ModStrDamPierce",
    "StrCritChanceStat": "eskillincasemasteryX", "ModPierceChance": "StrSkillPiercingChance",
    "strModAllResistancesNeg": "strModAllResistances", "MapPlayAllRes": "strModAllResistances", "MapPlayBlock": "ItemStats1r",
    "MapGlobExp": "TooltipHUDExperienceBar", "MapGlobGF": "LimitedEventGoldFindPercent", "MapGlobMF": "LimitedEventMagicFindPercent",
    "ItemStatsrejuv2_PD2": "ItemStatsrejuv1", "SocketedTextOnly": "Socketable",
    "toaName": "toa", "toaDesc": "UseTokenOfAbsolution", "Giant Maimer": "Giantmaimer",
    "of Charged Bolt": "of Charged Bolts", "of Darkness": "Of Darkness", "of Disease": "Of Disease",
    "of Fortification": "Of Fortication", "of Frost Nova": "of Frost Novas", "of Searing": "Of Searing",
}


def words(text):
    """The text without colour codes, format codes, numbers and punctuation."""
    return re.sub(r"ÿc.|%[-+]?\d*[a-z]|\W|\d", "", text)


def texts(folder):
    files = sorted((data_tables.DATA / "local/lng" / folder).glob("*.json"))
    return {e["Key"]: e for f in files if f.name != "chinese-overlay.json" for e in json.loads(f.read_text(encoding="utf-8-sig"))}


class ItemLineLanguages(unittest.TestCase):
    def test_lines_d2r_translates_are_translated(self):
        data_tables.need(self)
        hd = texts("strings")
        for folder in ("strings", "strings-legacy"):
            own = texts(folder)
            for key, source in SAME_LINE.items():
                with self.subTest(folder=folder, key=key):
                    bad = [lang for lang in set(hd[key]) - {"id", "Key", "enUS"} if words(own[key][lang]) not in
                           (words(hd[source][lang]), words(own.get(source, {}).get(lang, hd[source][lang])))]
                    self.assertEqual(bad, [])
                    self.assertNotEqual(own[key]["deDE"], own[key]["enUS"])
                    codes = {lang: text.count("%") for lang, text in own[key].items() if lang not in ("id", "Key")}
                    self.assertEqual(set(codes.values()), {own[key]["enUS"].count("%")})


if __name__ == "__main__":
    unittest.main()

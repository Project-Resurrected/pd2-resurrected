"""#3905: War Cry's text promised a stun and Battle Orders' text stamina; neither skill gives it."""
import json
import re
import unittest

import data_tables as dt

STUN = {"enUS": "stun", "zhTW": "\u660f", "deDE": "bet\u00e4ub|l\u00e4hm", "esES": "atur", "frFR": "assomm", "itIT": "stord", "koKR": "\uae30\uc808",
        "plPL": "osza\u0142am", "esMX": "atur", "jaJP": "\u30b9\u30bf\u30f3", "ptBR": "atord", "ruRU": "\u043e\u0433\u043b\u0443\u0448", "zhCN": "\u660f"}
STAMINA = {"enUS": "stamina", "zhTW": "\u7cbe\u529b|\u8010\u529b", "deDE": "ausdauer", "esES": "aguante|resistencia", "frFR": "endurance", "itIT": "vigore",
           "koKR": "\uc9c0\uad6c\ub825|\uc2a4\ud0dc\ubbf8\ub098", "plPL": "wytrzyma\u0142o", "esMX": "vigor", "jaJP": "\u30b9\u30bf\u30df\u30ca", "ptBR": "vigor",
           "ruRU": "\u0432\u044b\u043d\u043e\u0441\u043b\u0438\u0432", "zhCN": "\u8010\u529b"}
STUN_DAMAGE_FUNCTION = "7"  # missiles pSrvDmgFunc: D2R's stun, for calc4 frames


class SkillTextsMatch(unittest.TestCase):
    def setUp(self):
        dt.need(self)
        self.skills = {r["skill"]: r for r in dt.committed_rows("skills")}
        self.desc = {r["skilldesc"].lower(): r for r in dt.committed_rows("skilldesc")}

    def check(self, skill, words):
        row = self.desc[self.skills[skill]["skilldesc"].lower()]
        for folder in ("strings", "strings-legacy"):
            texts = {e["Key"]: e for e in json.loads((dt.DATA / f"local/lng/{folder}/skills.json").read_text(encoding="utf-8-sig"))}
            for key in (row["str short"], row["str long"]):
                for lang, text in texts[key].items():
                    if lang not in ("id", "Key"):
                        self.assertTrue(text.strip(), (folder, key, lang))
                        self.assertIsNone(re.search(words[lang], text.lower()), (folder, key, lang, text))

    def test_war_cry_does_not_stun_and_does_not_say_so(self):
        skill = self.skills["War Cry"]
        missile = {r["Missile"]: r for r in dt.committed_rows("missiles")}[skill["srvmissilea"]]
        self.assertEqual((skill["EType"], missile["EType"]), ("", ""))
        self.assertNotEqual(missile["pSrvDmgFunc"], STUN_DAMAGE_FUNCTION)
        self.check("War Cry", STUN)

    def test_battle_orders_gives_no_stamina_and_does_not_say_so(self):
        skill = self.skills["Battle Orders"]
        self.assertEqual([skill[f"aurastat{i}"] for i in range(1, 7)], ["maxmana", "maxhp", "", "", "", ""])
        self.check("Battle Orders", STAMINA)


if __name__ == "__main__":
    unittest.main()

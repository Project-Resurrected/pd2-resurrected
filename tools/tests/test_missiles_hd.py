"""pd2_missiles_hd on synthetic tables (no PD2 or D2R data)."""
import json
import sys
import tempfile
import unittest
from pathlib import Path

from data_tables import ROOT, table

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import pd2_missiles_hd as H  # noqa: E402
from pd2_table import Table, excel  # noqa: E402


D2R = "Missile|CelFile\r\nthrowaxe|MissileHandAxe\r\nancient throwing axe|MissileHandAxe\r\nbighead1|BigHead\r\n" \
      "shock field on ground|Expansion\\ShockField\r\n"
MODELS = {"dependencies": {}, "throwaxe": "missile_hand_axe", "ancient_throwing_axe": "missile_hand_axe",
          "bighead_1": "bighead_lightning_missile", "shock_field_on_ground": "expansion_shock_field"}
# D2R's rows, then PD2's: a CelFile match (folder prefix differs), PD2-only art, and a name D2R would underscore
MOD = D2R + "splitthrowaxe|MissileHandAxe\r\nurehChargedGround|expansion\\shockfield\r\nzharbolts|ZharBolt\r\n" \
            "iskatubliz1|iskatubliz\r\nA3 Merc fireball|BigHead\r\n"
LIKES = {"zharbolts": "bighead1", "iskatubliz1": "shock field on ground"}


class EntriesTests(unittest.TestCase):
    def test_celfile_match_and_lines(self):
        self.assertEqual(H.entries(table(MOD), table(D2R), MODELS, LIKES), {
            "splitthrowaxe": "missile_hand_axe", "ureh_charged_ground": "expansion_shock_field",
            "a_3_merc_fireball": "bighead_lightning_missile", "zharbolts": "bighead_lightning_missile",
            "iskatubliz_1": "expansion_shock_field"})

    def test_refusals(self):
        cases = [
            ({"zharbolts": "bighead1"}, r"no HD model for 1 new missiles.*iskatubliz1 \(iskatubliz\)"),
            (LIKES | {"splitthrowaxe": "bighead1"}, "'splitthrowaxe' has a CelFile match"),
            (LIKES | {"throwaxe": "bighead1"}, "not new: throwaxe"),
            (LIKES | {"zharbolts": "nope"}, "'nope' has no missiles.json entry"),
        ]
        for likes, msg in cases:
            with self.subTest(msg), self.assertRaisesRegex(H.MissileHdError, msg):
                H.entries(table(MOD), table(D2R), MODELS, likes)
        with self.assertRaisesRegex(H.MissileHdError, "already has 'bighead_1'"):
            H.entries(table(D2R + "bighead_1|BigHead\r\n"), table(D2R), MODELS, {})
        with self.assertRaisesRegex(H.MissileHdError, "already has 'zap_one'"):
            H.entries(table(D2R + "zapOne|BigHead\r\n"), table(D2R), MODELS | {"zap_one": "x"}, {})

    def test_hd_key_is_the_name_d2r_looks_up(self):
        for name, key in {"bighead1": "bighead_1", "bomb in air": "bomb_in_air", "teethRathma": "teeth_rathma",
                          "skbowarrow1Dclone": "skbowarrow_1_dclone", "A3 Merc fireball": "a_3_merc_fireball",
                          "brutemoltenboulder-flyingrocks": "brutemoltenboulder_flyingrocks", "ABc12": "a_bc_12",
                          "diablo's fire (a) ": "diablos_fire__a"}.items():
            with self.subTest(name=name):
                self.assertEqual(H.hd_key(name), key)


class RuleTests(unittest.TestCase):
    def test_rule_writes_d2r_map_plus_new_missiles(self):
        with tempfile.TemporaryDirectory() as tmp:
            d2r, out, rule = Path(tmp) / "d2r", Path(tmp) / "out", Path(tmp) / "missiles-hd.tsv"
            for root, text in ((d2r, D2R), (out, MOD)):
                (root / "global" / "excel").mkdir(parents=True)
                (root / "global" / "excel" / "missiles.txt").write_bytes(text.replace("|", "\t").encode("latin-1"))
            (d2r / H.HD).parent.mkdir(parents=True)
            (d2r / H.HD).write_text(json.dumps(MODELS), "utf-8")
            rule.write_text("# missile\tlike\nzharbolts\tbighead1\niskatubliz1\tshock field on ground\n", "utf-8")
            pd2 = Path(tmp) / "pd2" / "global" / "missiles"
            pd2.mkdir(parents=True)
            (pd2 / "iskatubliz.dcc").write_bytes(b"dcc")
            (pd2 / "unused.dcc").write_bytes(b"x")
            H.apply(rule, Path(tmp) / "pd2", d2r, out)
            written = json.loads((out / H.HD).read_text("utf-8"))
            # legacy mode: PD2's own DCC for a row that uses it, nothing else (#350)
            self.assertEqual([p.name for p in (out / "global" / "missiles").iterdir()], ["iskatubliz.dcc"])
            self.assertEqual((out / "global" / "missiles" / "iskatubliz.dcc").read_bytes(), b"dcc")
        self.assertEqual(list(written)[:len(MODELS)], list(MODELS))  # D2R's entries first, dependencies leading
        self.assertEqual(written["splitthrowaxe"], "missile_hand_axe")
        self.assertEqual(len(written), len(MODELS) + 5)


CLASSIC_CELS = set("""bigheadredlightningmissile bonefingers electricnova_red firenova greenbonespeartrail holylight001 infernotrail
iskatu_hurricane_rocks1 iskatu_hurricane_rocks2 iskatubliz iskatublizimpact iskatulighningmissile iskatumagicorb mslcpl
mslcpm mslcps msllpl msllpm msllps necrofiremedium necrofiresmall necrofissurecrack necrofissuresmoke volcano_rock_white
zhararmageddonfire zhararmageddonrock zharbolt zharexplode""".split())


class CommittedMissileModels(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        data = ROOT / "files/data"
        cls.models = json.loads((data / H.HD).read_text("utf-8-sig"))
        cls.missiles = Table(excel(data) / "missiles.txt")
        cls.names = {row[0] for row in cls.missiles.rows if row[0]}

    def test_every_listed_missile_has_hd_model(self):
        # #1588: every row using these classic DCCs
        column = self.missiles.header.index("CelFile")
        seen = set()
        for row in self.missiles.rows:
            if row[0] and (cel := H.cel(row, column)) in CLASSIC_CELS:
                seen.add(cel)
                self.assertIn(H.hd_key(row[0]), self.models, row[0])
        self.assertEqual(seen, CLASSIC_CELS)

    def test_every_missile_has_the_key_d2r_looks_up(self):
        # #3705: a missile without one draws nothing in HD. D2R's own map lacks these 13 of its own missiles.
        gaps = {"engorgecorpseeffect", "colossal thunderstorm"} | {f"nihlathak{part}" for part in (
            "control", "swoosh", "debris1", "debris2", "debris3", "debris4", "glow", "glow2", "hole", "holelight",
            "bonechips")}
        self.assertEqual({name for name in self.names if H.hd_key(name) not in self.models}, gaps)

    def test_lucion_nova_draws_only_on_moving_carriers(self):
        model = "lucion_nova_arc"
        carriers = {"lucionnovaslow", "lucionnovafast"}
        self.assertEqual({k for k, v in self.models.items() if v == model}, carriers)
        for carrier in carriers:
            self.assertIn(carrier, self.names)
            self.assertIn(carrier + "hit", self.names)
            self.assertEqual(self.models[carrier + "hit"], "null")
        unit = json.loads((ROOT / f"files/data/hd/missiles/{model}.json").read_bytes())
        path, = [c["filename"] for e in unit["entities"] for c in e["components"]
                 if c["type"] == "VfxDefinitionComponent"]
        self.assertEqual(path, f"data/hd/vfx/particles/missiles/lightning_strike/{model}.particles")
        self.assertEqual(unit["dependencies"]["particles"], [{"path": path}])
        self.assertTrue((ROOT / "files" / path).is_file())

    def test_zhar_projectile_lookup_keys(self):
        # Actual casts use word separators even though the table names have no spaces (#3107).
        self.assertEqual(self.models["zhar_bolts"], self.models["firebolt"])
        self.assertEqual(self.models["zhar_fireball"], self.models["fireball"])

    def test_zhar_armageddon_effects_are_isolated(self):
        folder = ROOT / "files/data/hd/missiles"
        self.assertEqual(self.models["nova"], "electric_nova")
        self.assertEqual(self.models["armageddonrock"], "expansion_armageddon_rock")
        self.assertEqual(self.models["armageddonexplosion"], "exp_arrow_explode")
        self.assertEqual(self.models["Zharexplodingarrowexp"], "exp_arrow_explode")
        self.assertEqual(self.models["zhar_nova_orb_hit_missile"], "zhar_electric_nova")
        for missile, model, skills in (
            ("ZharNovaOrbHitMissile", "zhar_electric_nova", []),
            ("Zhararmageddonrock", "zhar_armageddon_rock", []),
            ("Zhararmageddonexplosion", "zhar_armageddon_burst", ["ZharArmageddon"]),
        ):
            with self.subTest(missile=missile):
                self.assertIn(missile, self.names)
                self.assertEqual(self.models[missile], model)
                self.assertEqual(self.models[missile.lower()], model)
                unit = json.loads((folder / f"{model}.json").read_bytes())
                parts = [c for e in unit["entities"] for c in e["components"]]
                self.assertEqual([c["sourceSkill"] for c in parts if "sourceSkill" in c], skills)
                path, = [c["filename"] for c in parts if c["type"] == "VfxDefinitionComponent"]
                self.assertEqual(unit["dependencies"]["particles"], [{"path": path}])
                if model == "zhar_electric_nova":
                    self.assertTrue(path.endswith("/electric_nova/electric_nova_missile.particles"))
                else:
                    self.assertEqual(path, f"data/hd/vfx/particles/missiles/zhar/{model}.particles")
                    self.assertIn(b"rathmaBone_flame_gradient.texture", (ROOT / "files" / path).read_bytes())

    def test_no_pd2_missile_takes_an_empty_d2r_model(self):
        # #3797: D2R ships these three definitions without any effect. Only its own missiles may keep them.
        users = {"expansion_firenova": {"dragonbreath_missile"}, "fsexplode": {"suicidefireexplode"}, "teleport": {"teleport"}}
        for model, missiles in users.items():
            self.assertEqual({k for k, v in self.models.items() if v == model}, missiles, model)

    def test_new_lightning_bolts_draw_as_d2rs(self):
        # #3797: the bolt itself draws the lightning; its hits draw nothing, as for D2R's "sentry lightning"
        for missile, model in (("sentrylightningbolt_pd2", "sentrylightningbolt"),
                               ("wispminionlightningbolt", "willowisplightningbolt")):
            self.assertIn(missile, self.names)
            self.assertEqual(self.models[H.hd_key(missile)], model)
        self.assertEqual(self.models["lightninghit"], "lightning_strike")
        unit = json.loads((ROOT / "files/data/hd/missiles/lightning_strike.json").read_bytes())
        layers = {}
        for entity in unit["entities"][1:]:
            parts = {c["type"]: c for c in entity["components"]}
            layers[parts["UnitSourceSkillFilterComponent"]["sourceSkill"]] = parts["VfxDefinitionComponent"]["filename"]
        for skill in ("sentry lightning", "Sentry Lightning_pd2", "WispMinionLightning"):
            self.assertEqual(layers[skill], "", skill)
        self.assertTrue(layers[""].endswith("/lightning_strike/LightningStrike.particles"))
        skills = Table(excel(ROOT / "files/data") / "skills.txt")
        cast = {row[0]: row[skills.header.index("cltmissile")] for row in skills.rows}
        self.assertEqual(cast["Sentry Lightning_pd2"], "sentrylightningbolt_pd2")
        self.assertEqual(cast["WispMinionLightning"], "wispminionlightningbolt")

    def test_parents_of_empty_hd_trails_have_a_model(self):
        # #2261: bone_spear_trail has no VFX. Its parents need their own models to draw in HD.
        empty = "bone_spear_trail"
        columns = [self.missiles.header.index(f"CltSubMissile{i}") for i in (1, 2, 3)]
        parents = {row[0] for row in self.missiles.rows if row[0] and
                   any(self.models.get(H.hd_key(row[i])) == empty for i in columns if row[i])}
        self.assertLessEqual({"bonespear", "serpentspear", "putriddefilerdungeonspear"}, parents)
        for name in sorted(parents):
            self.assertNotIn(self.models.get(H.hd_key(name), "null"), ("null", empty), name)

    def test_throw_fixture_missiles_have_hd_models(self):
        fixtures = {
            "split-throw": {"splitthrowaxe": "throwaxe", "splitthrowaxereturn": "throwaxe"},
            "double-throw": {"doublethrowaxe": "throwaxe", "doublethrowknife": "throwknife", "doublethrowjav": "javelin"},
        }
        for name, expected in fixtures.items():
            with self.subTest(fixture=name):
                patch = ROOT / "tests/game/fixtures" / name / "patches" / f"010-{name}.json"
                ops = json.loads(patch.read_text(encoding="utf-8"))["ops"]
                self.assertEqual({op["key"] for op in ops if op["op"] == "clone_row" and op["table"] == "missiles"},
                                 expected.keys())
                self.assertEqual({op["missile"]: op["like"] for op in ops if op["op"] == "missile_hd"}, expected)
                for row, donor in expected.items():
                    self.assertIn(row, self.names)
                    self.assertNotIn(self.models[donor], ("", "null"), donor)
                    # Double Throw and Split Throw draw these with the donor's model plus a wind streak (rmd_<model>_streak)
                    self.assertIn(self.models[row], (self.models[donor], f"rmd_{self.models[donor]}_streak"), row)


if __name__ == "__main__":
    unittest.main()

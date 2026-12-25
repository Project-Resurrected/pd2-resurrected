"""Double Throw and Split Throw draw their weapons with a wind streak (rmd_<model>_streak HD units);
every other missile, plain throws included, keeps its stock HD unit."""

import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
HD = ROOT / "files/data/hd/missiles"
STREAK_PARTICLES = "data/hd/vfx/particles/character/enemy/bladecreeper/blade_creeper_streaks.particles"

# missiles.json key -> the plain throw whose stock unit it wraps
STREAKED = {
    "doublethrowaxe": "throwaxe", "doublethrowknife": "throwknife", "doublethrowjav": "javelin",
    "splitthrowaxe": "throwaxe", "splitthrowaxereturn": "throwaxe",
    "splitthrowknife": "throwknife", "splitthrowknifereturn": "throwknife",
    "splitthrowjav": "javelin", "splitthrowjavreturn": "javelin",
    "splitthrowglaive": "glaive", "splitthrowglaivereturn": "glaive",
    "splitthrowpilum": "pilum", "splitthrowpilumreturn": "pilum",
}
# What entity_vfx1 draws in each streak unit: the stock weapon (the axe through its stock particles),
# plus the model every unit must list among its dependencies
WEAPONS = {
    "rmd_missile_hand_axe_streak": ("VfxDefinitionComponent",
                                    "data/hd/vfx/particles/missiles/missile_hand_axe/vfx_misslehandaxe.particles",
                                    "data/hd/items/weapon/axe/throwing_axe/throwing_axe.model"),
    "rmd_missile_dagger_streak": ("ModelDefinitionComponent",
                                  "data/hd/missiles/missile_dagger/throwing_knife.model",
                                  "data/hd/missiles/missile_dagger/throwing_knife.model"),
    "rmd_javelin_streak": ("ModelDefinitionComponent", "data/hd/missiles/javelin/javelin.model",
                           "data/hd/missiles/javelin/javelin.model"),
    "rmd_glaive_streak": ("ModelDefinitionComponent", "data/hd/missiles/glaive/glaive.model",
                          "data/hd/missiles/glaive/glaive.model"),
    "rmd_pilum_streak": ("ModelDefinitionComponent", "data/hd/missiles/pilum/pilum.model",
                         "data/hd/missiles/pilum/pilum.model"),
}
# Weapon model sizes (entity_vfx1); the javelin, glaive and pilum keep the stock size
SCALES = {"missile_hand_axe": 2.65, "missile_dagger": 1.5}


def unit(name):
    return json.loads((HD / f"{name}.json").read_text(encoding="utf-8"))


def component(entity, kind):
    return next(c for c in entity["components"] if c["type"] == kind)


class ThrowWeaponStreaks(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.models = json.loads((HD / "missiles.json").read_text(encoding="utf-8"))

    def test_only_the_throw_skills_use_streak_units(self):
        streaked = {key for key, model in self.models.items()
                    if isinstance(model, str) and model.startswith("rmd_") and model.endswith("_streak")}
        self.assertEqual(streaked, set(STREAKED))

    def test_plain_throws_keep_their_stock_units(self):
        for plain in sorted(set(STREAKED.values())):
            with self.subTest(plain=plain):
                self.assertFalse(self.models[plain].startswith("rmd_"), self.models[plain])
                self.assertFalse((HD / f"{self.models[plain]}.json").exists(), "a stock unit is overridden")

    def test_each_streak_unit_wraps_its_plain_throw(self):
        for key, plain in STREAKED.items():
            with self.subTest(key=key):
                name = f"rmd_{self.models[plain]}_streak"
                self.assertEqual(self.models[key], name)
                data = unit(name)
                self.assertEqual(data["name"], name)
                entities = {e["name"]: e for e in data["entities"]}
                self.assertLessEqual({"entity_root", "entity_vfx1", "entity_streak"}, entities.keys())
                streak = component(entities["entity_streak"], "VfxDefinitionComponent")
                self.assertEqual(streak["filename"], STREAK_PARTICLES)
                particles = [p["path"] for p in data["dependencies"]["particles"]]
                self.assertIn(STREAK_PARTICLES, particles)
                kind, weapon, model = WEAPONS[name]
                self.assertEqual(component(entities["entity_vfx1"], kind)["filename"], weapon)
                self.assertIn(model, [m["path"] for m in data["dependencies"]["models"]])
                if kind == "VfxDefinitionComponent":
                    self.assertIn(weapon, particles)

    def test_axe_and_knife_are_scaled(self):
        for model, scale in SCALES.items():
            with self.subTest(model=model):
                vfx = next(e for e in unit(f"rmd_{model}_streak")["entities"] if e["name"] == "entity_vfx1")
                self.assertEqual(component(vfx, "TransformDefinitionComponent")["scale"],
                                 {"x": scale, "y": scale, "z": scale})


if __name__ == "__main__":
    unittest.main()

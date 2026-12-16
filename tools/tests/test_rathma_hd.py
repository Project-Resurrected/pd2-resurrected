"""Check the shared Rathma corpse binding against the shipped HD files."""
import importlib.util
import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ART = ROOT / "art/monsters/rathma"
HD = ROOT / "files/data/hd/character"


class RathmaHD(unittest.TestCase):
    def test_shared_motion(self):
        import hashlib

        receipt = json.loads((ART / "src/motion.json").read_bytes())
        base = HD / "enemy/rathmabone"
        archive = base / "animation/combined.animations"
        self.assertEqual(hashlib.sha256(archive.read_bytes()).hexdigest(), receipt["archive_sha256"])
        machine = json.loads((base / "rathmaBone_state_machine.json").read_bytes())
        states = {s["_name"]: s["animationBindings"]["hth"] for s in machine["states"]}
        self.assertEqual(states, {s["name"]: s["clips"] for s in receipt["bindings"]})
        self.assertEqual(sum(len(t["settings"]) for t in machine["transitions"]), 289)
        self.assertEqual({a["name"] for a in machine["animations"]}, set(receipt["clips"]))
        self.assertEqual(states["Attack2"], ["attack1"])
        self.assertEqual(states["Cast"], ["skill2"])
        self.assertEqual(states["Knockback"], ["knockback"])
        self.assertEqual(states["Block"], ["gethit"])
        self.assertEqual(states["Run"], ["walk"])
        self.assertEqual(set(receipt["clips"]) - {c for row in states.values() for c in row},
                         {"attack2", "cast"})

    def test_palm_effects(self):
        unit = json.loads((HD / "enemy/rathmabone.json").read_bytes())
        hands = [e for e in unit["entities"] if e["name"].startswith("vfx_rathma_hand_")]
        self.assertEqual(sorted(e["id"] for e in hands), [4200000020, 4200000021])
        self.assertEqual({e["name"][-1] for e in hands}, {"L", "R"})
        for hand in hands:
            side = hand["name"][-1]
            parts = {c["type"]: c for c in hand["components"]}
            self.assertEqual(parts["EntityAttachmentDefinitionComponent"]["targetbone"], side + "_Wrist")
            self.assertFalse(parts["TransformDefinitionComponent"]["inheritOnlyPosition"])
            fx = parts["VfxDefinitionComponent"]
            self.assertTrue(fx["hardKillOnDestroy"])
            self.assertTrue(fx["filename"].endswith(f"/rathmaBone_fire_hand_{side}.particles"))
            self.assertIn(b"rathmaBone_flame_gradient.texture", (ROOT / "files" / fx["filename"]).read_bytes())

    def test_corpse_binding(self):
        spec = json.loads((ART / "monster.json").read_bytes())
        units = json.loads((HD / "monsters.json").read_bytes())
        for name in ("rathmaBone", "rathmaBoneClone"):
            self.assertEqual(units[name], spec["unit"])
        unit = json.loads((HD / "enemy/rathmabone.json").read_bytes())
        path, = [c["state_machine_filename"] for e in unit["entities"]
                 for c in e["components"] if c["type"] == "UnitRootComponent"]
        machine = json.loads((ROOT / "files" / path).read_bytes())
        dead, = [s for s in machine["states"] if s["modeId"] == 12]
        self.assertEqual(dead["animationBindings"]["hth"], ["dead"])

        module = importlib.util.spec_from_file_location("corpse", ART / "src/corpse.py")
        corpse = importlib.util.module_from_spec(module)
        module.loader.exec_module(corpse)
        del dead["animationBindings"]["hth"]
        corpse.bind_corpse(machine, spec, [{"Name": "dead"}])
        self.assertEqual(dead["animationBindings"]["hth"], ["dead"])
        with self.assertRaisesRegex(ValueError, "DD clip"):
            corpse.bind_corpse(machine, spec, [])

    def test_flame_routes(self):
        import csv

        data = ROOT / "files/data"

        def rows(table):
            with (data / f"global/excel/{table}.txt").open(encoding="latin1") as file:
                reader = csv.DictReader(file, delimiter="\t")
                return {row[reader.fieldnames[0]]: row for row in reader}

        monsters, skills, missiles = map(rows, ("monstats", "skills", "missiles"))
        folder = data / "hd/missiles"
        models = json.loads((folder / "missiles.json").read_bytes())
        for monster in ("rathmaBone", "rathmaBoneClone"):
            with self.subTest(monster=monster):
                spear = skills[monsters[monster]["Skill1"]]
                nova = skills[monsters[monster]["Skill2"]]
                trail = missiles[missiles[spear["cltmissile"]]["CltHitSubMissile1"]]
                teeth = missiles[nova["cltmissilea"]]
                self.assertEqual(models[teeth["Missile"]], "teeth_missile")
                self.assertEqual(models[missiles[spear["cltmissilea"]]["CltHitSubMissile1"]], "bone_spear")
                for parent in (trail, teeth):
                    for i, size in enumerate(("medium", "small", "medium"), 1):
                        model = models[parent[f"CltHitSubMissile{i}"]]
                        unit = json.loads((folder / f"{model}.json").read_bytes())
                        paths = {}
                        for entity in unit["entities"][1:]:
                            components = {c["type"]: c for c in entity["components"]}
                            skill = components["UnitSourceSkillFilterComponent"]["sourceSkill"]
                            paths[skill] = components["VfxDefinitionComponent"]["filename"]
                        blue = f"data/hd/vfx/particles/missiles/rathma/ground_fire_{size}.particles"
                        self.assertEqual(paths.get(parent["Skill"], paths[""]), blue)
                        self.assertIn(b"rathmaBone_flame_gradient.texture", (ROOT / "files" / blue).read_bytes())
                        if i != 1:  # Shared with the Nihlathak map event.
                            self.assertEqual(set(paths), {"", "RathmaBoneSpear", "RathmaTeethNova"})
                            self.assertTrue(paths[""].endswith(f"/vfx_ground_fire_{size}.particles"))
        self.assertEqual(models["rathmafiremedium_short"], "ground_fire_medium")
        self.assertEqual(models["rathma_fissurecrack_1"], "rathma_fissure")
        self.assertEqual(models["rathma_fissuresmoke_1"], "expansion_eruption_smoke")

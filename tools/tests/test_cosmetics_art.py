"""The inventory Cosmetics tab: the shipped options table (files/data/global/excel/d2rloader/core-rules/cosmetics.txt),
the local-only art, and the art tool's pure steps (tools/cosmetics_art.py)."""
import csv
import hashlib
import json
import re
import subprocess
import sys
import tempfile
from unittest.mock import Mock, patch
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import angelic_footsteps  # noqa: E402
import cosmetics_art  # noqa: E402
import genesis_footsteps  # noqa: E402

COLUMNS = ["Category", "Choice", "Name", "Note", "Requirement", "Preview", "Effect", "Unit", "Attr", "Milestone"]


def table(path):
    with path.open(encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f, delimiter="\t"))


class OptionsTable(unittest.TestCase):
    def test_shipped_rows_are_the_real_choices(self):
        text = cosmetics_art.TABLE.read_bytes()
        self.assertTrue(text.endswith(b"\n") and b"\r" not in text, "the loader's table needs LF lines")
        rows = table(cosmetics_art.TABLE)
        self.assertEqual(list(rows[0]), COLUMNS)
        store = (ROOT / "plugin/common/player_store.h").read_text(encoding="utf-8")
        aura = dict(re.findall(r"(MaxLevel|None|Chronicle) = (\d+)", store.split("struct AuraChoice")[1].split("};")[0]))
        portal = dict(re.findall(r"(Follow|Chronicle|Retired|Blue|Invader|Wake) = (\d+)", store.split("struct PortalChoice")[1].split("};")[0]))
        bosses = re.findall(r"\{(\d+), \d+, \"(\w+)\"\}", (ROOT / "plugin/common/cosmetic_aura.h").read_text())
        # None first and never locked; then D2R's own reward, the level 99 aura and the three boss rewards. No filler.
        self.assertEqual([(r["Choice"], r["Requirement"] == "") for r in rows if r["Category"] == "aura" and not r["Milestone"]],
                         [(aura["None"], True), (aura["Chronicle"], False), (aura["MaxLevel"], False)] +
                         [(c, False) for c, _ in bosses])
        self.assertEqual([(r["Choice"], r["Requirement"] == "") for r in rows if r["Category"] == "portal" and not r["Milestone"]],
                         [(portal["Blue"], True), (portal["Chronicle"], False), (portal["Wake"], False)])
        # #3541: Archangel's Wake is an account look with its own effect, never a milestone reward
        wake, = [r for r in rows if r["Category"] == "portal" and r["Choice"] == portal["Wake"]]
        self.assertEqual((wake["Name"], wake["Preview"], wake["Unit"], wake["Attr"]),
                         ("Archangel's Wake", "portal_wake", "data/hd/objects/vfx_only/town_portal.json", "ObjectState=1"))
        self.assertEqual(wake["Effect"], "data/hd/vfx/particles/objects/vfx_only/town_portal/vfx_town_portal.particles")
        # #3537: the retired Angelic Portal has no row; its stored value is never offered again
        self.assertNotIn(portal["Retired"], [r["Choice"] for r in rows if r["Category"] == "portal"])
        reward, = [r for r in rows if r["Milestone"]]
        self.assertEqual((reward["Milestone"], reward["Category"], reward["Choice"], reward["Preview"]),
                         ("milestone-6", "portal", portal["Invader"], "portal_invader"))
        self.assertTrue(reward["Effect"].endswith("/vfx_invader_portal_black.particles"))
        for r in rows:
            effect = r["Effect"]
            self.assertTrue(effect.startswith("data/hd/vfx/particles/") or effect.startswith("data:data/hd/global/ui/panel/chronicle/rewardanims/")
                            or ((r["Name"] == "None" or r["Milestone"]) and not effect), r)
            self.assertEqual(effect.startswith("data:"), r["Preview"].startswith("chronicle_"), r)
            self.assertLess(len(r["Category"]), 16, r)
            self.assertLess(max(len(r["Name"]), len(r["Preview"]) + 1), 40, r)
            self.assertLess(max(len(r["Note"]), len(r["Requirement"])), 64, r)
            self.assertTrue(all(32 <= ord(ch) < 127 for v in r.values() for ch in v), r)


    def test_genesis_is_a_separate_display_only_trail(self):
        steps = [r for r in table(cosmetics_art.TABLE) if r["Category"] == "footsteps"]
        self.assertEqual([(r["Choice"], r["Name"]) for r in steps],
                         [("1", "None"), ("2", "Chronicle Footsteps"), ("3", "Genesis Footsteps"), ("4", "Angelic Footprints")])
        genesis = steps[2]
        self.assertEqual(genesis["Requirement"], "Save a character in Genesis")
        self.assertFalse(genesis["Milestone"])
        self.assertEqual(genesis["Preview"], "footsteps_silver")
        data = ROOT / "files/data"
        for filename, field, name, header, symbol in (
                ("states", "state", "genesisfootsteps", "common/cosmetic_aura.h", "GenesisState"),
                ("missiles", "Missile", "genesisfootprint", "core-rules/cosmetics/chronicle.h", "GenesisPrint")):
            rows = table(data / f"global/excel/{filename}.txt")
            source = (ROOT / "plugin" / header).read_text()
            index = int(re.search(rf"{symbol} = (\d+);", source)[1])
            self.assertEqual([i for i, r in enumerate(rows) if r[field] == name or r["*ID"] == str(index)], [index])
            self.assertEqual((rows[index][field], rows[index]["*ID"]), (name, str(index)))
        self.assertFalse(any(rows[index][key] for key in ("pSrvDoFunc", "pSrvHitFunc", "CollideType", "Skill")))
        folder = data / "hd/missiles"
        models = json.loads((folder / "missiles.json").read_bytes())
        self.assertEqual(models["footprint"], "footsteps_01")
        unit = json.loads((folder / (models["genesisfootprint"] + ".json")).read_bytes())
        self.assertEqual(unit["dependencies"]["particles"], [{"path": genesis["Effect"]}])
        self.assertEqual([c["filename"] for e in unit["entities"] for c in e["components"]
                          if c["type"] == "VfxDefinitionComponent"], [genesis["Effect"]])


class GeneratedArt(unittest.TestCase):
    def test_angelic_is_its_own_display_only_trail(self):
        angelic = [r for r in table(cosmetics_art.TABLE) if r["Category"] == "footsteps"][3]
        self.assertEqual((angelic["Preview"], angelic["Effect"]), ("footsteps_angelic", angelic_footsteps.TARGET))
        self.assertTrue(angelic["Requirement"])
        store = (ROOT / "plugin/common/player_store.h").read_text()
        self.assertEqual(int(re.search(r"Angelic = (\d+);", store)[1]), int(angelic["Choice"]))
        data = ROOT / "files/data"
        ids = {}
        for filename, field, name, header, symbol in (
                ("states", "state", "angelicfootsteps", "common/cosmetic_aura.h", "AngelicState"),
                ("missiles", "Missile", "angelicfootprint", "core-rules/cosmetics/chronicle.h", "AngelicPrint")):
            rows = table(data / f"global/excel/{filename}.txt")
            index = int(re.search(rf"{symbol} = (\d+);", (ROOT / "plugin" / header).read_text())[1])
            # a new PD2R id: no other row claims its name or number
            self.assertEqual([i for i, r in enumerate(rows) if r[field] == name or r["*ID"] == str(index)], [index])
            self.assertEqual(len({r["*ID"] for r in rows}), len(rows))
            ids[filename] = rows[index]
        self.assertEqual((ids["states"]["*ID"], ids["missiles"]["*ID"]), ("292", "1129"))
        self.assertFalse(any(ids["missiles"][key] for key in ("pSrvDoFunc", "pSrvHitFunc", "CollideType", "Skill")))
        folder = data / "hd/missiles"
        model = json.loads((folder / "missiles.json").read_bytes())["angelicfootprint"]
        unit = json.loads((folder / f"{model}.json").read_bytes())
        self.assertEqual(unit["dependencies"]["particles"], [{"path": angelic["Effect"]}])
        self.assertEqual([c["filename"] for e in unit["entities"] for c in e["components"]
                          if c["type"] == "VfxDefinitionComponent"], [angelic["Effect"]])

    def test_angelic_rejects_unrecognized_source_or_modified_output(self):
        self.assertEqual(set(angelic_footsteps.OUTPUTS), set(genesis_footsteps.OUTPUTS))  # the same reviewed builds
        storage = Mock()
        storage.read.return_value = b"unrecognized"
        with tempfile.TemporaryDirectory() as folder:
            data = Path(folder)
            with self.assertRaisesRegex(ValueError, "Unreviewed Chronicle"):
                angelic_footsteps.build(storage, data)
            outputs = {hashlib.sha256(b"new").hexdigest(): hashlib.sha256(b"good").hexdigest()}
            with patch.object(angelic_footsteps, "OUTPUTS", outputs), patch.object(angelic_footsteps, "_white_gold") as render:
                storage.read.return_value = b"new"
                render.return_value = b"bad"
                with self.assertRaisesRegex(ValueError, "Unexpected Angelic"):
                    angelic_footsteps.build(storage, data)
                self.assertEqual(list(data.iterdir()), [])
                render.return_value = b"good"
                angelic_footsteps.build(storage, data)
                self.assertEqual((data / angelic_footsteps.TARGET.removeprefix("data/")).read_bytes(), b"good")

    def test_genesis_rejects_unrecognized_source_or_modified_output(self):
        storage = Mock()
        storage.read.return_value = b"unrecognized"
        with tempfile.TemporaryDirectory() as folder:
            data = Path(folder)
            with self.assertRaisesRegex(ValueError, "Unreviewed Chronicle"):
                genesis_footsteps.build(storage, data)
            outputs = {hashlib.sha256(src).hexdigest(): hashlib.sha256(dst).hexdigest()
                       for src, dst in ((b"old", b"first"), (b"new", b"second"))}
            with patch.object(genesis_footsteps, "OUTPUTS", outputs), patch.object(genesis_footsteps, "_silver_smoke") as render:
                storage.read.return_value = b"new"
                render.return_value = b"first"
                with self.assertRaisesRegex(ValueError, "Unexpected Genesis"):
                    genesis_footsteps.build(storage, data)
                self.assertEqual(list(data.iterdir()), [])
                render.return_value = b"second"
                genesis_footsteps.build(storage, data)
                self.assertEqual((data / genesis_footsteps.TARGET.removeprefix("data/")).read_bytes(), b"second")

    def test_generated_art_requires_effects_and_both_previews(self):
        with tempfile.TemporaryDirectory() as folder:
            data = Path(folder)
            paths = []
            for preview, generator in (("silver", genesis_footsteps), ("angelic", angelic_footsteps)):
                paths.append(data / generator.TARGET.removeprefix("data/"))
                for suffix in ("", "_locked"):
                    name = f"cosmetics_preview_footsteps_{preview}{suffix}"
                    paths += [data / cosmetics_art.PANEL / f"{name}.sprite",
                              data / cosmetics_art.LEGACY / "pd2r" / f"{name}.dc6"]
            for path in paths:
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(b"asset")
            cosmetics_art.verify_generated_art(data)
            for path in paths:
                with self.subTest(asset=path.name):
                    path.write_bytes(b"")
                    with self.assertRaisesRegex(FileNotFoundError, "Missing or empty generated"):
                        cosmetics_art.verify_generated_art(data)
                    path.write_bytes(b"asset")

    def test_dev_install_refreshes_pre_silver_previews(self):
        installer = (ROOT / "tools/install.ps1").read_text()
        required = installer.split("$requiredArt = @(", 1)[1].split(")", 1)[0]
        self.assertNotIn("footsteps_genesis", required)
        for ext in ("sprite", "dc6"):
            for suffix in ("", "_locked"):
                for preview in ("silver", "angelic"):
                    self.assertIn(f"cosmetics_preview_footsteps_{preview}{suffix}.{ext}", required)
        self.assertIn("FX_Angelic_Footprint.particles", required)

    def test_derived_art_is_gitignored(self):
        # derived from Blizzard art: rendered for the release package, never committed
        names = [f"files/data/{cosmetics_art.PANEL}/cosmetics_{n}.sprite" for n in ("backdrop", "tab", "preview_aura_rathma")]
        names += ["files/" + genesis_footsteps.TARGET, "files/" + angelic_footsteps.TARGET, "files/data/global/ui/panel/pd2r/cosmetics_card.dc6",
                  "files/data/global/ui/panel/chronicle/rewardanims/chroniclereward_footsteps_a.dc6"]
        out = subprocess.run(["git", "check-ignore", *names], cwd=ROOT, capture_output=True, text=True).stdout.split()
        self.assertEqual(sorted(out), sorted(names))

    def test_the_release_renders_it(self):
        self.assertIn("tools/cosmetics_art.py", (ROOT / ".github/workflows/release.yml").read_text(encoding="utf-8"))


class Art(unittest.TestCase):
    def test_wake_picker_has_clearance_without_changing_other_previews(self):
        rows = {r["Preview"]: r for r in cosmetics_art.rows()}
        with tempfile.TemporaryDirectory() as tmp:
            for preview, expected in (("portal_wake", "896x800"), ("portal_invader", "700x800")):
                with patch.object(subprocess, "run", side_effect=subprocess.CalledProcessError(1, "fx")) as render:
                    with self.assertRaises(subprocess.CalledProcessError):
                        cosmetics_art.render(rows[preview], ROOT, ROOT, Path(tmp))
                args = render.call_args.args[0]
                self.assertEqual(args[args.index("--size") + 1], expected)
                self.assertEqual(args[args.index("--frames") + 1], "60")
        # The leftmost motes extend past the old 350 px half-width.
        effect = np.zeros((*cosmetics_art.WAKE_RENDER[::-1], 3))
        cx = effect.shape[1] // 2
        effect[400, [cx - 359, cx + 347]] = 255
        tile = cosmetics_art.frame_effect(effect)
        self.assertEqual(tile.shape, (296, 210, 4))

    def test_inset_frame_keeps_the_border_and_opens_the_centre(self):
        panel = np.full((300, 200, 4), 255.0)
        panel[10:-10, 10:-10, :3] = 5  # a light border round a dark inside
        frame = cosmetics_art.inset_frame(panel, (500, 400), c=30)
        self.assertEqual(frame.shape, (400, 500, 4))
        inside = cosmetics_art.opening(frame)
        self.assertTrue(inside[200, 250] and inside[11, 11] and not inside[5, 5] and not inside[395, 495])

    def test_silver_preview_preserves_dark_smoke_and_bright_sparks(self):
        contrast = np.zeros((90, 90, 3))
        contrast[10:40, 20:70] = 80
        contrast[50:80, 20:70] = -90
        tile, = cosmetics_art.frame_effects([contrast], dark=True)
        delta = tile[..., :3] - cosmetics_art.slate()
        self.assertLess(delta.min(), -30)
        self.assertGreater(delta.max(), 80)

    def test_black_portal_darkens_a_lit_tile(self):
        opacity = np.zeros((100, 100, 3))
        opacity[25:75, 25:75] = 255
        tile, = cosmetics_art.frame_effects([opacity], dark=True)
        self.assertGreater(cosmetics_art.slate().std(axis=(0, 1)).min(), 3)
        np.testing.assert_array_equal(cosmetics_art.slate(), cosmetics_art.slate())
        self.assertLess(tile[148, 105, :3].max(), 1)
        self.assertGreater(tile[148, 5, :3].min(), 10)
        self.assertGreater(cosmetics_art.locked(tile)[..., 0].max(), 100)

    def test_whole_effect_fits_the_slot_and_locked_is_grey(self):
        effect = np.zeros((800, 700, 3))
        effect[200:300, 100:600] = [200, 40, 40]  # wider than the slot's shape: shrunk to fit, not cropped
        out = cosmetics_art.frame_effect(effect)
        self.assertEqual(out.shape, (296, 210, 4))
        ys, xs = np.nonzero(out[..., 0] > 100)
        self.assertAlmostEqual((xs.max() - xs.min() + 1) / 210, 0.88, delta=0.02)
        self.assertTrue(xs.min() > 8 and xs.max() < 202)
        grey = cosmetics_art.locked(out)
        self.assertTrue(np.allclose(grey[..., 0], grey[..., 2]))
        self.assertGreater(grey[..., 0].max() - grey[..., 0].min(), 150)


class NoEffect(unittest.TestCase):
    def test_none_tile_is_a_readable_no_sign(self):
        tile = cosmetics_art.nothing()
        self.assertEqual(tile.shape, (296, 210, 4))
        self.assertGreater(tile[148, 105, 0], 120)          # the slash crosses the centre
        self.assertGreater(tile[148, 105 + 52, 0], 120)     # the ring
        self.assertLess(tile[148 + 30, 105 - 30, 0], 60)    # dark inside, off the slash


class Loop(unittest.TestCase):
    def test_loop_ends_where_it_starts(self):
        frames = [np.full((2, 2, 3), float(i)) for i in range(60)]
        out = cosmetics_art.loop(frames, 48, 12)
        self.assertEqual(len(out), 48)
        self.assertEqual(out[0][0, 0, 0], 48)    # frame 48 continues frame 47
        self.assertEqual(out[47][0, 0, 0], 47)
        self.assertEqual(out[12][0, 0, 0], 12)


if __name__ == "__main__":
    unittest.main()

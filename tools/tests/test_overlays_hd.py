"""pd2_overlays_hd on synthetic tables (no PD2 or D2R data)."""
import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import data_tables  # noqa: E402
import pd2_overlays_hd as H  # noqa: E402

D2R = "overlay|Filename|Character\r\nbattleorders|BattleOrders|common\r\nteleport|Teleport|sorceress\r\n"
# the merged table: D2R's rows, then PD2's appended ones with the blank Character tables.json leaves them
MERGED = D2R + "teleport_debuff|teleport_debuff|\r\nMendelnEvent|Extra\\GolemCast|\r\ndclone_t8_aura|aurared|\r\n"
RULE = "# overlay\tlike\nteleport_debuff\tteleport\nmendelnevent\tbattleorders\ndclone_t8_aura\tbattleorders\n"


def setup(tmp: Path, rule: str = RULE) -> tuple[Path, Path, Path]:
    d2r, out, path = tmp / "d2r", tmp / "out", tmp / "merge" / "vfx-overlays.tsv"
    for root, text in ((d2r, D2R), (out, MERGED)):
        (root / "global" / "excel").mkdir(parents=True)
        (root / "global" / "excel" / "overlay.txt").write_bytes(text.replace("|", "\t").encode("latin-1"))
    for folder, name in (("common", "battleorders"), ("sorceress", "teleport")):
        (d2r / H.HD / folder).mkdir(parents=True, exist_ok=True)
        (d2r / H.HD / folder / f"{name}.json").write_text(json.dumps({"type": "OverlayDefinition", "name": name}))
    path.parent.mkdir()
    path.write_text(rule, "utf-8")
    return d2r, out, path


class RuleTests(unittest.TestCase):
    def test_new_rows_get_the_like_folder_and_a_copied_json(self):
        with tempfile.TemporaryDirectory() as tmp:
            d2r, out, rule = setup(Path(tmp))
            H.apply(rule, Path(tmp) / "pd2", d2r, out)
            rows = (out / "global" / "excel" / "overlay.txt").read_text("latin-1").splitlines()
            self.assertEqual(rows[3:], ["teleport_debuff\tteleport_debuff\tsorceress",
                                        "MendelnEvent\tExtra\\GolemCast\tcommon", "dclone_t8_aura\taurared\tcommon"])
            self.assertEqual(rows[:3], D2R.replace("|", "\t").splitlines())  # D2R's rows untouched
            # the file name keeps PD2's spelling (JSON keys and names are case-sensitive)
            copied = json.loads((out / H.HD / "common" / "MendelnEvent.json").read_text("utf-8"))
            self.assertEqual(copied, {"type": "OverlayDefinition", "name": "MendelnEvent"})
            self.assertTrue((out / H.HD / "sorceress" / "teleport_debuff.json").is_file())
            # D2R's file name splits a letter from a digit (its own doubledamage1 is doubledamage_1.json)
            copied = json.loads((out / H.HD / "common" / "dclone_t_8_aura.json").read_text("utf-8"))
            self.assertEqual(copied["name"], "dclone_t_8_aura")

    def test_authored_particle_replaces_both_references_and_is_imported(self):
        with tempfile.TemporaryDirectory() as tmp:
            rel = "hd/vfx/particles/green.particles"
            d2r, out, rule = setup(Path(tmp), RULE.replace(
                "teleport_debuff\tteleport", f"teleport_debuff\tteleport\t{rel}"))
            stock = "data/hd/vfx/particles/gold.particles"
            texture = "data/hd/vfx/textures/shared.texture"
            donor = {
                "name": "teleport",
                "dependencies": {"particles": [{"path": stock}], "textures": [{"path": texture}]},
                "entities": [{"components": [{"type": "VfxDefinitionComponent", "filename": stock}]}],
            }
            donor_path = d2r / H.HD / "sorceress" / "teleport.json"
            donor_path.write_text(json.dumps(donor), encoding="utf-8")
            with self.assertRaisesRegex(H.OverlayHdError, "missing from files/data"):
                H.apply(rule, Path(tmp) / "pd2", d2r, out)
            asset = Path(tmp) / "files" / "data" / rel
            asset.parent.mkdir(parents=True)
            asset.write_bytes(b"authored particle")

            H.apply(rule, Path(tmp) / "pd2", d2r, out)

            result = json.loads((out / H.HD / "sorceress" / "teleport_debuff.json").read_text("utf-8"))
            self.assertEqual(result["dependencies"], {
                "particles": [{"path": f"data/{rel}"}], "textures": [{"path": texture}],
            })
            self.assertEqual(result["entities"][0]["components"][0]["filename"], f"data/{rel}")
            self.assertEqual((out / rel).read_bytes(), asset.read_bytes())
            self.assertEqual(json.loads(donor_path.read_text("utf-8")), donor)

    def test_refusals(self):
        cases = [
            ("# x\nteleport_debuff\tteleport\ndclone_t8_aura\tteleport\n", r"no HD overlay for 1 new overlays.*MendelnEvent"),
            (RULE + "battleorders\tteleport\n", "not new: battleorders"),
            (RULE.replace("mendelnevent\tbattleorders", "mendelnevent\tnope"), "'nope' has no D2R overlay json"),
            ("teleport_debuff\n", r"line 1: want 'overlay<tab>like\[<tab>particles\]'"),
        ]
        for rule, msg in cases:
            with self.subTest(msg), tempfile.TemporaryDirectory() as tmp:
                d2r, out, path = setup(Path(tmp), rule)
                with self.assertRaisesRegex(H.OverlayHdError, msg):
                    H.apply(path, Path(tmp) / "pd2", d2r, out)


class CommittedOverlays(unittest.TestCase):
    def test_static_fields_debuff_has_an_effect(self):
        # #3805: D2R's holyshockhit.json, the old stand-in, holds no effect. `lightning` has the same classic art.
        state = {r["state"]: r for r in data_tables.rows("states")}["staticfield_debuff"]
        art = {r["overlay"]: r["Filename"] for r in data_tables.rows("overlay")}
        self.assertEqual(art[state["overlay1"]], art["lightning"])
        unit = json.loads(data_tables.text("hd/overlays/common/staticfield_debuff.json"))
        effects = [c["filename"] for e in unit["entities"] for c in e["components"]]
        self.assertEqual(effects, ["data/hd/vfx/particles/overlays/common/lightning/ShockhitSm_overlay.particles"])


if __name__ == "__main__":
    unittest.main()

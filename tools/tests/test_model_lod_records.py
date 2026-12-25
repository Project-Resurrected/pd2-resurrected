"""model_lod_records.py (#2732): its records equal the ones D2RLoader 1.4 saved for the same models (pinned below)."""
import json
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import model_lod_records as M  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
RUFF = "hd/character/enemy/ruff_a4_dark/equipment"
# From a loader-written <game>/d2rloader/data/model_lod_records.json (D2RLoader 1.4.0-beta, this mod's files)
LOADER = {
    "data/hd/character/enemy/ruff_a4_dark/equipment/body.model": (256, [
        (0, 1301744, 2885037859, ["a83817c02446f6bba8fe95bf2c2d1740ceace940d28f373f0100000059000400",
                                  "08f81ac01ca86240771ad5be35f51a404709e840599f323f010000004f000400"]),
        (1, 857168, 3188613475, None), (2, 565040, 4253045756, None), (3, 259704, 3204654959, None)]),
    "data/hd/character/enemy/ruff_a4_dark/equipment/staff.model": (64, [
        (0, 83760, 2035696213, ["3a3c99be4ec992c036e272bf3a3c993ef0abb840e6bd143f0100000001002000"]),
        (1, 55120, 452206560, None), (2, 55120, 508354399, None), (3, 55120, 500916426, None),
        (4, 55120, 389897761, None)]),
}


class ModelLodRecords(unittest.TestCase):
    def test_fnv1a(self):
        self.assertEqual(M.fnv1a(""), 0x811C9DC5)
        self.assertEqual(M.fnv1a("a"), 0xE40C292C)
        self.assertEqual(M.fnv1a("Data/HD/X.model"), M.fnv1a("data/hd/x.model"))

    def test_matches_loader_records(self):
        src = ROOT / "files" / "data"
        with tempfile.TemporaryDirectory() as tmp:
            data = Path(tmp)
            (data / M.LOD_DESC).parent.mkdir(parents=True)
            shutil.copyfile(src / M.LOD_DESC, data / M.LOD_DESC)
            shutil.copytree(src / RUFF, data / RUFF, ignore=shutil.ignore_patterns("*.json"))
            self.assertEqual(M.write(data), 2)
            lines = (data / M.RECORDS).read_text(encoding="utf-8").splitlines()
            got = {r["path"]: r for r in json.loads("\n".join(lines))["models"]}
            self.assertEqual(len(lines), 4)   # one model per line, for the plugin's merge
            self.assertEqual(lines[0], '{"models": [')
            self.assertEqual(lines[-1], "]}")
            before = (data / M.RECORDS).stat().st_mtime_ns
            M.write(data)
            self.assertEqual((data / M.RECORDS).stat().st_mtime_ns, before)   # unchanged: not rewritten
        self.assertEqual(set(got), set(LOADER))
        for path, (mtype, lods) in LOADER.items():
            self.assertEqual(got[path]["model_type"], mtype)
            self.assertEqual(len(got[path]["lods"]), len(lods))
            for rec, (lod, size, crc, meshes) in zip(got[path]["lods"], lods):
                self.assertEqual((rec["lod"], rec["file_size"], rec["file_crc"], rec["mesh_flipbook"]), (lod, size, crc, False))
                if meshes:
                    self.assertEqual(rec["meshes"], meshes)

    def test_many_models_keep_their_own_size_and_crc(self):
        """The files are read by several threads: each record still gets its own file's values, in path order."""
        import struct
        import zlib
        with tempfile.TemporaryDirectory() as tmp:
            data, models = Path(tmp), [f"data/hd/env/model/pd2r25d/x/m{i:02}.model" for i in range(40)]
            (data / M.LOD_DESC).parent.mkdir(parents=True)
            (data / "hd/env/model/pd2r25d/x").mkdir(parents=True)
            rows = b""
            for i, m in enumerate(models):   # two LODs each (mask bits 1 and 2), no meshes, one shared LOD block
                at = 4 + len(models) * 44 - (i * 44 + 36)
                rows += struct.pack("<I24xB3x3I", M.fnv1a(m), 0b110, 2, at, 5)
            # lod_entries: a row's LODs start at row + 36 + rel; 4 + r1 is the first row
            (data / M.LOD_DESC).write_bytes(struct.pack("<2i", len(models), 4) + rows + struct.pack("<4x3I3I", 0, 0, 0, 0, 0, 0))
            want = []
            for i, m in enumerate(models):
                want.append((m, []))
                for k in (0, 1):
                    blob = bytes([i, k]) * (52 + 1000 * ((i * 7 + k) % 5) + i)
                    (data / (m[5:-6] + f"_lod{k}.model")).write_bytes(blob)
                    want[-1][1].append((k, len(blob), zlib.crc32(blob[104:])))
            got = [(r["path"], [(x["lod"], x["file_size"], x["file_crc"]) for x in r["lods"]]) for r in M.records(data)]
            self.assertEqual(got, want)

    def test_a_linked_model_missing_from_the_bin_fails_and_writes_nothing(self):
        import struct
        with tempfile.TemporaryDirectory() as tmp:
            data = Path(tmp)
            (data / M.LOD_DESC).parent.mkdir(parents=True)
            (data / M.LOD_DESC).write_bytes(struct.pack("<2i", 0, 4))   # an empty, stale bin (#3043)
            model = data / "hd/env/model/pd2r25d/x/a_lod0.model"
            model.parent.mkdir(parents=True)
            model.write_bytes(b"m")
            self.assertEqual(M.write(data), 0)   # not linked: the loader prepares it
            (data / M.RECORDS).unlink()
            with self.assertRaises(ValueError) as e:
                M.write(data, linked=["hd/env/model/pd2r25d"])
            self.assertIn("model_lod_desc.bin", str(e.exception))
            self.assertFalse((data / M.RECORDS).exists())


if __name__ == "__main__":
    unittest.main()

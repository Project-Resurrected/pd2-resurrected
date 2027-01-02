"""Exercise prewarm_model_lod.py using a folder-style mod's data directory."""

import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import prewarm_model_lod as prewarm  # noqa: E402


class ModelPrewarmTest(unittest.TestCase):
    def setUp(self):
        root = tempfile.TemporaryDirectory()
        self.addCleanup(root.cleanup)
        self.data = Path(root.name)
        self.models = self.data / "hd/env/model/pd2r25d"

    def test_reads_only_2_5d_models_without_writing(self):
        files = {
            self.models / "floor/first_lod0.model": b"a" * 64,
            self.models / "walls/second_lod0.MODEL": b"b" * 48,
            self.models / "readme.txt": b"",
            self.models.parent / "outside.model": b"",
        }
        for path, content in files.items():
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(content)

        self.assertEqual(prewarm.prewarm(self.data), 2)
        for path, content in files.items():
            self.assertEqual(path.read_bytes(), content)

    def test_reports_short_model(self):
        self.models.mkdir(parents=True)
        (self.models / "short.model").write_bytes(b"short")
        with self.assertRaisesRegex(OSError, "short model header"):
            prewarm.prewarm(self.data)

    def test_reports_missing_model_folder(self):
        with self.assertRaisesRegex(OSError, "no 2.5D models found"):
            prewarm.prewarm(self.data)

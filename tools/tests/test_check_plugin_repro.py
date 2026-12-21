"""check_plugin_repro finds a missing /Brepro mark and an embedded checkout path (#2537)."""
import contextlib
import io
import os
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import check_plugin_repro as repro  # noqa: E402


def image(debug_type: int, tail: bytes = b"") -> bytes:
    """A minimal PE32+ with one section holding one debug directory entry."""
    d = bytearray(0x400)
    struct.pack_into("<I", d, 0x3C, 0x40)
    struct.pack_into("<H", d, 0x46, 1)       # sections
    struct.pack_into("<H", d, 0x54, 240)     # optional header size
    struct.pack_into("<II", d, 0x58 + 160, 0x1000, 28)                  # debug data directory
    struct.pack_into("<IIII", d, 0x58 + 240 + 8, 0x100, 0x1000, 0x100, 0x200)  # section
    struct.pack_into("<I", d, 0x200 + 12, debug_type)
    return bytes(d) + tail


ROOT = r"\work\pd2r"


class CheckPluginRepro(unittest.TestCase):
    def test_reproducible_image_passes(self):
        self.assertEqual(repro.problems(image(16, rb"\core-rules\almanac.cpp"), [ROOT]), [])

    def test_test_presentation_trust_fails(self):
        self.assertEqual(repro.problems(image(16, b"..pd2r-presentation-test-trust.."), []), ["trusts test presentation keys"])

    def test_timestamped_image_fails(self):
        self.assertEqual(repro.problems(image(2), []), ["not linked with /Brepro"])

    def test_path_in_either_slash_case_or_width_fails(self):
        for tail in (b"/WORK/pd2r/plugin/a.cpp", r"\work\pd2r\a".encode("utf-16-le"), "/work/pd2r/a".encode("utf-16-le")):
            self.assertEqual(len(repro.problems(image(16, tail), [ROOT])), 1, tail)

    def test_main_normalises_a_dotdot_root(self):
        with tempfile.TemporaryDirectory() as tmp:
            dll = Path(tmp) / "a.dll"
            dll.write_bytes(image(16, os.path.abspath(tmp).encode() + b"/x.h"))
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(repro.main(["--root", os.path.join(tmp, "plugin", ".."), str(dll)]), 1)


if __name__ == "__main__":
    unittest.main()

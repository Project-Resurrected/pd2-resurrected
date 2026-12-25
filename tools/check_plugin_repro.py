r"""Fails when a built plugin DLL can differ between two builds of one commit (#2537): no /Brepro mark (so it carries a
link timestamp), or a checkout path inside it. Also fails a DLL built with test presentation keys (#3540): it never ships. CTest runs it on the DLLs: plugin\build.ps1 -Tests.

  py -3 tools/check_plugin_repro.py --root <checkout> [--root <toolkit>] <dll>...
"""
import argparse
import os
import struct
import sys
from pathlib import Path

DEBUG_REPRO = 16  # IMAGE_DEBUG_TYPE_REPRO: the linker's /Brepro mark
TEST_TRUST = b"pd2r-presentation-test-trust"  # presentation::TestTrustMark


def debug_types(data: bytes) -> list:
    """The debug directory entry types of a PE32+ image."""
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    sections, opt_size = struct.unpack_from("<H", data, pe + 6)[0], struct.unpack_from("<H", data, pe + 20)[0]
    opt = pe + 24
    rva, size = struct.unpack_from("<II", data, opt + 112 + 6 * 8)
    for i in range(sections):
        vsize, vaddr, _, raw = struct.unpack_from("<IIII", data, opt + opt_size + i * 40 + 8)
        if size and vaddr <= rva < vaddr + vsize:
            start = rva - vaddr + raw
            return [struct.unpack_from("<I", data, at + 12)[0] for at in range(start, start + size, 28)]
    return []


def embedded(data: bytes, root: str) -> bool:
    """Whether the folder `root` is in the image: either slash, any case, narrow or UTF-16."""
    hay = data.lower().replace(b"/", b"\\")
    root = root.rstrip("\\/").replace("/", "\\").lower()
    return any(root.encode(enc) in hay for enc in ("utf-8", "utf-16-le"))


def problems(data: bytes, roots: list) -> list:
    bad = [] if DEBUG_REPRO in debug_types(data) else ["not linked with /Brepro"]
    bad += ["trusts test presentation keys"] if TEST_TRUST in data else []
    return bad + [f"holds the path {r}" for r in roots if embedded(data, r)]


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--root", action="append", required=True)
    ap.add_argument("dll", nargs="+", type=Path)
    args = ap.parse_args(argv)
    roots = [os.path.abspath(r) for r in args.root]  # CMake passes <plugin>/.., which no DLL holds
    failed = 0
    for dll in args.dll:
        for why in problems(dll.read_bytes(), roots):
            print(f"{dll.name}: {why}")
            failed = 1
    return failed


if __name__ == "__main__":
    sys.exit(main())

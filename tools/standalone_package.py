"""Build the standalone manual / Nexus 7z from a staged release: the mod content packed as one MPQ (#3237).

    py -3 tools/standalone_package.py --tree TREE --manifest dist/release-manifest.json [--out dist/standalone]

TREE is the mod folder the toolkit `release/stage.py` staged, or the complete PD2Resurrected-<version>.7z it packaged (extracted here).
Every file of TREE must match release-manifest.json by path, size and sha256. <folder>.mpq/ becomes an MPQ v1 archive
(zlib, listfile, attributes; D2R reads only v1, which ends at 4 GiB, #3124), read back and compared with the manifest;
everything else stays outside it. Writes <out>/<folder>-<version>-standalone.7z and <out>/SHA256SUMS. Publishes nothing:
<out> is never a GitHub release asset. Fails when the MPQ is at or above --max-mpq. Needs StormLib (--stormlib, else
PD2R_STORMLIB, else the shared build of docs/agents/local-tools.md), 7-Zip and the toolkit (D2R_TOOLKIT).
"""
import argparse
import ctypes
import hashlib
import json
import os
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path, PurePosixPath

import pd2_table
from prepare_release import FILTER_TARGET, RECAP_LAYOUT, RECAP_TARGET, filter_lookups

ROOT = Path(__file__).resolve().parent.parent
V1_LIMIT = 4 << 30
MAX_MPQ = 3840 << 20          # 3.75 GiB: fail with 256 MiB of the v1 range left
GITHUB_ASSET_LIMIT = 2 << 30
INSTALL = ROOT / "docs" / "manual-install.md"

# StormLib.h at the pin 44ebfbfc109d (the DLL docs/agents/local-tools.md lists); an ANSI build
MPQ_CREATE = 0x00100000 | 0x00200000   # listfile + attributes, format v1
MPQ_FILE_COMPRESS = 0x00000200
MPQ_COMPRESSION_ZLIB = 0x02
NEXT_SAME = 0xFFFFFFFF        # 0 would leave every sector after the first uncompressed
STREAM_FLAG_READ_ONLY = 0x00000100
SFILE_INFO_FLAGS = 53
INVALID_SIZE = 0xFFFFFFFF


class PackageError(Exception):
    pass


def default_stormlib() -> Path:
    given = os.environ.get("PD2R_STORMLIB")
    return Path(given) if given else (Path.home() / "source/repos/mxl2012-d2r-71a8403/build/StormLib/Release/StormLib.dll")


def load_stormlib(dll: Path):
    if not dll.is_file():
        raise PackageError(f"no StormLib at {dll}: pass --stormlib or set PD2R_STORMLIB (docs/agents/local-tools.md)")
    storm = ctypes.WinDLL(str(dll), use_last_error=True)
    handle, dword, text = ctypes.c_void_p, ctypes.c_uint32, ctypes.c_char_p
    out = ctypes.POINTER(handle)
    for name, args, result in (
            ("SFileCreateArchive", [text, dword, dword, out], ctypes.c_int),
            ("SFileAddFileEx", [handle, text, text, dword, dword, dword], ctypes.c_int),
            ("SFileOpenArchive", [text, dword, dword, out], ctypes.c_int),
            ("SFileOpenFileEx", [handle, text, dword, out], ctypes.c_int),
            ("SFileGetFileSize", [handle, ctypes.POINTER(dword)], dword),
            ("SFileGetFileInfo", [handle, ctypes.c_int, ctypes.c_void_p, dword, ctypes.POINTER(dword)], ctypes.c_int),
            ("SFileReadFile", [handle, ctypes.c_void_p, dword, ctypes.POINTER(dword), ctypes.c_void_p], ctypes.c_int),
            ("SFileCloseFile", [handle], ctypes.c_int),
            ("SFileCloseArchive", [handle], ctypes.c_int)):
        fn = getattr(storm, name)
        fn.argtypes, fn.restype = args, result
    return storm


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        while chunk := f.read(1 << 20):
            h.update(chunk)
    return h.hexdigest()


def read_manifest(path: Path):
    """(mod folder name, version, {relative path: entry}, empty dirs) of a stage.py release-manifest.json."""
    man = json.loads(path.read_text("utf-8"))
    folder = PurePosixPath(man["install_root"]).name
    if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+(?:[-+][A-Za-z0-9.-]+)?", man["display_version"]):
        raise PackageError("unsafe release version")
    files = {f["path"]: f for f in man["files"]}
    if len({rel.casefold() for rel in files}) != len(man["files"]):
        raise PackageError("duplicate manifest file")
    for rel, item in files.items():
        if rel.startswith(f"{folder}.mpq/") and item.get("ownership", "managed") != "managed":
            raise PackageError(f"cannot pack a writable file: {rel}")
    plugins = {rel.casefold() for rel in files}
    if folder == "PD2Resurrected" or FILTER_TARGET in plugins:
        if plugins & {"d2rloader/plugins/pyre-lootfilter.dll", "d2rloader/plugins/unhoarder.dll"}:
            raise PackageError("cannot ship two loot filters together")
        # This manifest also goes to the launcher. Refuse a missing, preserved or stale lookup in either build.
        companions = json.loads((ROOT / "companions/manifest.json").read_text("utf-8"))
        dll = files.get(FILTER_TARGET, {})
        if dll.get("ownership") != "managed" or dll.get("sha256") != companions["loot_filter_sha256"]:
            raise PackageError("missing or mismatched managed loot filter")
        for rel in filter_lookups(companions).values():
            source = files.get(f"{folder}.mpq/{rel}")
            lookup = files.get(rel)
            if (not source or not lookup or lookup.get("ownership") != "managed"
                    or (lookup["size"], lookup["sha256"]) != (source["size"], source["sha256"])):
                raise PackageError(f"missing or mismatched managed filter lookup: {rel}")
    if folder == "PD2Resurrected" or RECAP_TARGET in plugins:
        if "d2rloader/plugins/death-recap.dll" in plugins:
            raise PackageError("duplicate Death Recap plugin")
        pins = json.loads((ROOT / "companions/manifest.json").read_text("utf-8"))
        for rel, key in ((RECAP_TARGET, "death_recap_sha256"),
                         (f"{folder}.mpq/{RECAP_LAYOUT}", "death_recap_layout_sha256")):
            item = files.get(rel, {})
            if item.get("ownership") != "managed" or item.get("sha256") != pins[key]:
                raise PackageError(f"missing or mismatched managed Death Recap file: {rel}")
    dirs = man.get("empty_dirs", [])
    for rel in [folder, *files, *dirs]:   # these become paths under --out
        p = PurePosixPath(rel)
        if not p.parts or p.as_posix() != rel or p.is_absolute() or ".." in p.parts or "\\" in rel or ":" in rel:
            raise PackageError(f"unsafe path in {path.name}: {rel!r}")
    return folder, man["display_version"], files, dirs


def check_tree(tree: Path, files: dict) -> None:
    found = {p.relative_to(tree).as_posix() for p in tree.rglob("*") if p.is_file()}
    if found != set(files):
        raise PackageError(f"{tree} is not the manifest's release: missing {sorted(set(files) - found)[:5]}, "
                           f"extra {sorted(found - set(files))[:5]}")
    for rel, f in files.items():
        p = tree / rel
        if p.stat().st_size != f["size"] or sha256(p) != f["sha256"]:
            raise PackageError(f"{p} differs from the manifest (size or sha256)")


def entry_name(rel: str) -> bytes:
    if not rel.isascii():
        raise PackageError(f"non-ASCII name cannot go into the MPQ: {rel}")
    return rel.replace("/", "\\").encode("ascii")


def build_mpq(storm, content: Path, members: list, mpq: Path) -> None:
    archive = ctypes.c_void_p()
    # Keep open-addressing lookups for missing base-game files inexpensive.
    if not storm.SFileCreateArchive(os.fsencode(mpq), MPQ_CREATE, 2 * (len(members) + 2), ctypes.byref(archive)):
        raise PackageError(f"StormLib cannot create {mpq} (error {ctypes.get_last_error()})")
    try:
        for n, rel in enumerate(members):
            if not storm.SFileAddFileEx(archive, os.fsencode(content / rel), entry_name(rel), MPQ_FILE_COMPRESS,
                                        MPQ_COMPRESSION_ZLIB, NEXT_SAME):
                raise PackageError(f"StormLib cannot add {rel} (error {ctypes.get_last_error()}) after {n} of "
                                   f"{len(members)} files, {mpq.stat().st_size:,} bytes: MPQ v1 ends at {V1_LIMIT:,}")
    except BaseException:
        storm.SFileCloseArchive(archive)
        raise
    if not storm.SFileCloseArchive(archive):   # writes the tables, (listfile) and (attributes)
        raise PackageError(f"StormLib cannot finish {mpq} (error {ctypes.get_last_error()}): MPQ v1 ends at 4 GiB")


def read_member(storm, archive, name: bytes):
    """(flags, size, sha256, bytes if small) of one archive entry; None when it cannot be read in full."""
    handle = ctypes.c_void_p()
    if not storm.SFileOpenFileEx(archive, name, 0, ctypes.byref(handle)):
        return None
    try:
        flags, high = ctypes.c_uint32(), ctypes.c_uint32()
        size = storm.SFileGetFileSize(handle, ctypes.byref(high))
        if size == INVALID_SIZE or high.value or not storm.SFileGetFileInfo(
                handle, SFILE_INFO_FLAGS, ctypes.byref(flags), 4, None):
            return None
        h, kept, left = hashlib.sha256(), [], size
        buf, got = ctypes.create_string_buffer(1 << 20), ctypes.c_uint32()
        while left:
            if not storm.SFileReadFile(handle, buf, min(left, len(buf)), ctypes.byref(got), None) or not got.value:
                return None
            chunk = buf.raw[:got.value]
            h.update(chunk)
            if name == b"(listfile)":
                kept.append(chunk)
            left -= got.value
        return flags.value, size, h.hexdigest(), b"".join(kept)
    finally:
        storm.SFileCloseFile(handle)


def verify_mpq(storm, mpq: Path, expected: dict) -> None:
    """`expected`: {relative path: manifest entry} of the archive's content."""
    with open(mpq, "rb") as f:
        head = f.read(32)
    if head[:4] != b"MPQ\x1a" or struct.unpack_from("<H", head, 12)[0] != 0:
        raise PackageError(f"{mpq} is not an MPQ v1 archive")
    archive = ctypes.c_void_p()
    if not storm.SFileOpenArchive(os.fsencode(mpq), 0, STREAM_FLAG_READ_ONLY, ctypes.byref(archive)):
        raise PackageError(f"StormLib cannot reopen {mpq} (error {ctypes.get_last_error()})")
    try:
        listing = read_member(storm, archive, b"(listfile)")
        if not listing or read_member(storm, archive, b"(attributes)") is None:
            raise PackageError(f"{mpq} has no readable (listfile) and (attributes)")
        listed = set(listing[3].decode("ascii").splitlines()) - {"(listfile)", "(attributes)"}
        if listed != {entry_name(rel).decode() for rel in expected}:
            raise PackageError(f"{mpq}: (listfile) does not name exactly the packed files")
        for rel, f in expected.items():
            got = read_member(storm, archive, entry_name(rel))
            if not got or got[1:3] != (f["size"], f["sha256"]) or not got[0] & MPQ_FILE_COMPRESS:
                raise PackageError(f"{mpq}: {rel} does not read back as the manifest's compressed file")
    finally:
        storm.SFileCloseArchive(archive)


def size_line(label: str, size: int) -> str:
    return f"{label}: {size:,} bytes ({size / (1 << 30):.3f} GiB)"


def toolkit_release():
    """The toolkit `release/package_release.py`: its 7-Zip finder and 7z settings."""
    sys.path.insert(0, str(pd2_table.toolkit(ROOT) / "release"))
    import package_release
    return package_release


def build(tree: Path, manifest: Path, out: Path, stormlib: Path, max_mpq: int = MAX_MPQ) -> Path:
    if not 0 < max_mpq < V1_LIMIT:
        raise PackageError(f"--max-mpq must be below the MPQ v1 limit of {V1_LIMIT:,}")
    storm = load_stormlib(stormlib)
    pr = toolkit_release()
    folder, version, files, dirs = read_manifest(manifest)
    prefix = f"{folder}.mpq/"
    packed = {rel[len(prefix):]: f for rel, f in files.items() if rel.startswith(prefix)}
    if not packed:
        raise PackageError(f"{manifest.name} has no {prefix} content")
    out = out.resolve()
    work = out / ".w"   # short: StormLib opens ANSI paths of at most 260 characters
    final = out / f"{folder}-{version}-standalone.7z"
    for stale in (final, out / "SHA256SUMS"):
        stale.unlink(missing_ok=True)
    shutil.rmtree(work, ignore_errors=True)
    work.mkdir(parents=True)
    try:
        if tree.is_file():
            sevenzip = pr.find_7z()
            if not sevenzip:
                raise PackageError(pr.NO_7Z)
            subprocess.run([sevenzip, "x", "-bd", "-y", f"-o{work / 'x'}", str(tree.resolve())], check=True,
                           stdout=subprocess.DEVNULL)
            tree = work / "x" / folder
        tree = tree.resolve()
        check_tree(tree, files)
        mod = work / folder
        for rel in files:
            if not rel.startswith(prefix):
                (mod / rel).parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(tree / rel, mod / rel)
        for rel in dirs:
            if not rel.startswith(prefix):
                (mod / rel).mkdir(parents=True, exist_ok=True)
        mod.mkdir(exist_ok=True)
        shutil.copyfile(INSTALL, mod / "INSTALL.md")
        mpq = mod / f"{folder}.mpq"
        build_mpq(storm, tree / f"{folder}.mpq", sorted(packed), mpq)
        size = mpq.stat().st_size
        print(f"{size_line('packed MPQ v1', size)}; {size_line('release limit', max_mpq)}")
        if size >= max_mpq:
            raise PackageError(f"the packed MPQ is {size:,} bytes, at or above the {max_mpq:,} byte limit (#3237)")
        verify_mpq(storm, mpq, packed)
        print(f"MPQ verified: {len(packed)} files match {manifest.name}")
        pr.write_7z(mod, final)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    total = final.stat().st_size
    note = ("over GitHub's 2 GiB asset limit, retain separately for review"
            if total >= GITHUB_ASSET_LIMIT else "under GitHub's 2 GiB asset limit; not added to the release")
    print(f"{size_line('standalone 7z', total)}; {note}")
    (out / "SHA256SUMS").write_text(f"{sha256(final)}  {final.name}\n", "utf-8", newline="\n")
    print(f"wrote {final}")
    return final


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--tree", type=Path, required=True, help="staged mod folder, or the complete release 7z")
    ap.add_argument("--manifest", type=Path, required=True, help="that staging's release-manifest.json")
    ap.add_argument("--out", type=Path, default=ROOT / "dist" / "standalone")
    ap.add_argument("--stormlib", type=Path, default=default_stormlib())
    ap.add_argument("--max-mpq", type=int, default=MAX_MPQ, metavar="BYTES",
                    help=f"fail at or above this packed size (default {MAX_MPQ}, below {V1_LIMIT})")
    a = ap.parse_args(argv)
    try:
        build(a.tree, a.manifest, a.out, a.stormlib, a.max_mpq)
    except (PackageError, OSError, ValueError, KeyError, RuntimeError, subprocess.CalledProcessError) as e:
        print(f"standalone: {e!r}" if isinstance(e, KeyError) else f"standalone: {e}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())

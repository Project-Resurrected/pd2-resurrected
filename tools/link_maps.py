"""Link a mod install to 2.5D maps that are already built (#3054): no build key, never a build.

    py -3 tools/link_maps.py MOD_DATA

Prefer the linked tree, else the newest with the installed presets and complete images.
An incompatible tree is not a first install. Exit 2: none yet (install.ps1 builds them once).
Not named pd2_25d_*: that would change every map cache key.
"""
import json
import os
import sys
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
import native_lava_maps  # noqa: E402
import pd2_25d_install as I  # noqa: E402


def pick(installed: Path, mod_data: Path) -> Path | None:
    # A repack can move UVs and change model names together (#3279). Compare presets once,
    # independent of the game build and unrelated table changes. The bin is checked in main.
    presets = I.git_digests(mod_data, [f.relative_to(mod_data).as_posix()
                                      for f in (mod_data / "hd/env/preset/pd2r25d").glob("*.json")])

    def matches(tree):
        try:
            rec = json.loads((tree / I.MANIFEST).read_text("utf-8"))
            return (all(rec["checked"].get(r) == digest for r, digest in presets.items())
                    and rec["images"] == I.inventory(tree))
        except (OSError, ValueError, KeyError, TypeError, AttributeError):
            return False

    current = mod_data / I.IMAGES[0]
    if current.is_junction():
        tree = Path(os.path.realpath(current)).parents[len(Path(I.IMAGES[0]).parts) - 1]
        if matches(tree):
            return tree
    # "." marks a tree being written (<key>.<pid>.tmp) or deleted (.del), as prune_installed skips them
    done = [t for t in installed.iterdir() if "." not in t.name and (t / I.MANIFEST).is_file()] if installed.is_dir() else []
    for tree in sorted(done, key=lambda t: (t / I.MANIFEST).stat().st_mtime, reverse=True):
        if matches(tree):
            return tree
    if done:
        raise I.InstallError("no complete 2.5D images match the installed presets; refresh the map cache before installing")
    return None


def main(argv=None) -> int:
    mod_data = Path((argv or sys.argv[1:])[0])
    if native_lava_maps.restore(mod_data):   # its presets and bin match no map tree (#3644)
        print("native lava taken off: run tools/native_lava_maps.py again")
    I.check_mod_bin(I.ROOT / "files" / "data", mod_data)   # #3043: a stale bin fails here, not as a startup assert
    tree = pick(Path(I.default_cache()) / "installed", mod_data)
    if tree is None:
        print("no built 2.5D maps yet", file=sys.stderr)
        return 2   # install.ps1 then builds them once with pd2_25d_install.py
    print(f"2.5D maps: {tree} ({I.point(tree, mod_data)} links made)")
    print(f"model records: {I.R.write(mod_data, linked=I.IMAGES[:1])} -> {mod_data / I.R.RECORDS}")   # #2732
    return 0


if __name__ == "__main__":
    sys.exit(main())

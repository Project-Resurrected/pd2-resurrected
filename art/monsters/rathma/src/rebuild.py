"""Build the reviewed master in a fresh local author folder. Never installs it."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

from assetkit.monster3d import common, motion, phases


def run(*args):
    subprocess.run(args, check=True)


def author(command, *args):
    run(sys.executable, "-m", "assetkit.monster3d", "author", command,
        "--monster", "monster.json", *args)


def blender(*args):
    run(common.BLENDER, "-b", "master.blend", "-noaudio", "--python-exit-code", "1",
        "-P", "src/relink_maps.py", *args)


def build(index):
    work = Path.cwd()
    if any(Path(name).exists() for name in ("stage", "export", "raw4", "render", "release", "model_lod_desc.bin")):
        raise SystemExit("Use a fresh work folder with the reviewed master and local motion inputs")
    if Path(common.MONSTER_FILE).resolve() != work / "monster.json":
        raise SystemExit("Set ASSETKIT_M3D_MONSTER to the local monster.json")
    maps = Path(os.environ.get("RATHMA_MAPS", "parts")).resolve()
    for path, expected in json.loads(Path("src/maps.json").read_bytes()).items():
        if hashlib.sha256((maps / path).read_bytes()).hexdigest() != expected:
            raise ValueError(f"Changed Blender map {path}")
    motion.check(work, phases._blender)
    blender("-P", phases.BL / "author_bl.py", "--", "export", work / "export")
    author("hd", "export", "stage")
    run(sys.executable, "src/apply_fire.py")
    run(sys.executable, "src/slots.py")
    shutil.copyfile(index, "model_lod_desc.bin")
    author("index", "stage", "model_lod_desc.bin")
    run(sys.executable, "src/index_glow.py", "stage", "model_lod_desc.bin")

    blender("-P", "src/pins.py", "-P", phases.BL / "author_bl.py", "--", "render",
            "src/classic.json", work / "raw4", "--ss", "2")
    run(sys.executable, "src/spectral.py")
    author("legacy", "render", "stage/data")
    run(sys.executable, "src/lockcorpse.py")
    author("check", "stage", "stage/data")
    Path("review/4").mkdir(parents=True, exist_ok=True)
    run(sys.executable, "src/audit4.py")
    shutil.copytree("stage/data/global", Path("release") / "global")
    author("manifest", "master.blend", "export", "stage", "release", "manifest.json")


if __name__ == "__main__":
    build(Path(sys.argv[1]).resolve())

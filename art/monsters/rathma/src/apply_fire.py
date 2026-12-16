"""Apply the reviewed fire and glow to a freshly built Rathma HD stage."""

import json
import subprocess
import sys
from pathlib import Path

work = Path(__file__).resolve().parents[1]


def run(*args):
    subprocess.run([sys.executable, *args], cwd=work, check=True)


if __name__ == "__main__":
    if not (work / "export/bind.npz").is_file():
        raise SystemExit("Run the approved Blender export first")
    run("src/cold.py")
    run(
        "-m",
        "assetkit.monster3d.s5_glow",
        "stage/overlay",
        "--sets",
        "0=src/figure_glow.png,1=src/cathedral_glow.png",
        "--set-rgb",
        "48,153,255",
        "--mask-size",
        "2048",
        "--die-fade",
        "--report",
        "vfx/glow.json",
    )
    run("src/emitters.py", "stage/overlay")
    glow = json.loads((work / "vfx/glow.json").read_bytes())
    if glow["keep_glow_on_corpse"] or set(glow["sets"]) != {"0", "1"}:
        raise ValueError("Expected two fading glow sets")
    run("src/vfxcheck.py")

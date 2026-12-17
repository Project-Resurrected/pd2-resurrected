"""Offline HD hand audit. Run from the mod root, toolkit 39a33e97 in PYTHONPATH."""

import argparse
import csv
import inspect
from pathlib import Path

import numpy as np
from assetkit.fx import render
from assetkit.monster3d.common import D2R
from assetkit.view import camera, fxcli, gr2

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("root", type=Path, help="HD overlay root containing hd/")
parser.add_argument("out", type=Path, help="fresh directory for this clip and facing")
parser.add_argument("clip", help="resolved HD animation name")
parser.add_argument("frames", type=int)
parser.add_argument("--speed", type=float, default=256, help="COF speed, e.g. DT 150")
parser.add_argument("--key", type=int, choices=range(8), default=0)
parser.add_argument("--scale", type=float, default=1.0)
args = parser.parse_args()
clip, key, n, scale = args.clip, args.key, args.frames, args.scale
step = 256 / (25 * args.speed)
out = args.out
out.mkdir(exist_ok=False, parents=True)
records = []
hand_draws = {}
prepare = render.FxRenderer.prepare
draw = render.FxRenderer.render


def capture(self, effect, *args, **kw):
    result = prepare(self, effect, *args, **kw)
    path = getattr(effect, "path", "")
    if "_fire_hand_" in path:
        hand_draws[Path(path).stem[-1]] = set(map(id, result))
    return result


def audit(self, draws, cam, *args, **kw):
    # Pinned fxcli.run owns the exact posed unit, projection and live simulations.
    # Reuse this frame so all three passes see the same random particles.
    f = inspect.currentframe().f_back.f_locals
    image = draw(self, draws, cam, *args, **kw)
    unit = f["unit"]
    sk = unit.parts[0].skeleton
    pose = gr2.pose_at(sk, unit.clips[clip], f["ut"], **f["pkw"]).worlds

    def xy(name):
        return (
            cam.to_pixels(
                camera.rot_y(f["yaw"]) @ pose[sk.idx[name], :3, 3] * unit.root_scale,
                f["origin"],
            )
            - 0.5
        )

    sims = {
        "R": f["sims"][0][2],
        "L": next(s for e, _, _, s in f["siblings"] if "fire_hand_L" in e.path),
    }
    for side in "RL":
        ids = hand_draws[side]
        without = draw(self, [d for d in draws if id(d) not in ids], cam, *args, **kw)
        delta = np.maximum(0, image[..., :3].astype(float) - without[..., :3])
        # Visible bright core, measured after depth testing. No palm-centred search window.
        heat = np.minimum(delta[..., 2], delta[..., 1] * 1.35)
        peak = heat.max()
        y, x = np.where(heat >= max(15, 0.60 * peak))
        w = xy(side + "_Wrist")
        k = np.mean([xy(side + "_finger_" + ray + "_A") for ray in "AB"], axis=0)
        tip = np.mean([xy(side + "_finger_" + ray + "_B") for ray in "AB"], axis=0)
        core = (
            np.average(np.c_[x, y], weights=heat[y, x], axis=0)
            if len(x)
            else np.full(2, np.nan)
        )
        h = np.linalg.norm(k - w)
        reach = (core - k) @ (k - w) / max(h, 0.001)
        row = dict(
            foreshortened=h < 4 * scale,
            sparse=len(x) < 6 * scale**2,
            frame=len(records) // 2,
            side=side,
            time=f["t"],
            yaw=f["yaw"],
            scale=scale,
            hand_px=h,
            tip_px=np.linalg.norm(tip - w),
            distance_px=np.linalg.norm(core - k),
            signed_px=reach,
            reach_h=reach / max(h, 0.001),
            peak=peak,
            area=len(x),
            live=sum(l.n for l in sims[side].layers),
            draws=len(ids),
            render_layer_live=sum(
                l.n
                for l in sims[side].layers
                if any(r.enabled for r in l.slot.renderers)
            ),
        )
        for name, v in [("wrist", w), ("knuckle", k), ("core", core), ("distal", tip)]:
            row[name + "_x"], row[name + "_y"] = v
        records.append(
            {
                k: round(float(v), 3) if isinstance(v, (float, np.floating)) else v
                for k, v in row.items()
            }
        )
    return image


render.FxRenderer.prepare = capture
render.FxRenderer.render = audit
size = round(384 * scale)
fxcli.main(
    [
        "hd/vfx/particles/m3d/rathmaBone/rathmaBone_fire_hand_R.particles",
        "--unit",
        "hd/character/enemy/rathmabone.json",
        "--root",
        str(args.root.resolve()),
        "--root",
        str(D2R),
        "--size",
        f"{size}x{size}",
        "--scale",
        str(scale),
        "--ground",
        "#20212a",
        "--clip",
        clip,
        "--t",
        ".64",
        "--unit-t0",
        "-0.64",
        "--frames",
        str(n),
        "--dt",
        str(step),
        "--gif-fps",
        str(1 / step),
        "--facing",
        str(key),
        "--out",
        str(out),
        "--name",
        clip,
    ]
)
if len(records) != 2 * n:
    raise ValueError("incomplete per-hand frame audit")
with (out / "core.csv").open("w", newline="") as fp:
    writer = csv.DictWriter(fp, fieldnames=records[0])
    writer.writeheader()
    writer.writerows(records)

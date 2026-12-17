"""Pair a 1x measure_hands run with decoded Legacy and original approved art."""

import argparse
import json
from pathlib import Path

import numpy as np
from assetkit.formats import dcc
from assetkit.monster3d.author import VIEW_KEY, palette
from PIL import Image, ImageDraw, ImageFont

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("run", type=Path)
parser.add_argument("data", type=Path, help="Legacy data root containing global/")
parser.add_argument("mode", help="Legacy mode that matches the resolved clip")
parser.add_argument("ref", type=Path, help="approved ref folder")
parser.add_argument("--speed", type=float, default=256)
parser.add_argument("--label", required=True, help="build and motion source")
args = parser.parse_args()
run = args.run
metrics = json.loads((run / "metrics.json").read_bytes())
key = round((45 - metrics["unit_place"]["yaw"]) / 45) % 8
direction = next(d for d, k in VIEW_KEY.items() if k == key)
mode = args.mode.lower()
path = args.data / "global/monsters/$1/tr" / f"$1trlit{mode}hth.dcc"
legacy = dcc.decode(path.read_bytes())[direction][4]
assert len(legacy) == len(metrics["frames"])
assert metrics["camera"]["scale"] == 1 and metrics["size"] == [384, 384]
pal = palette("act1")
font = ImageFont.load_default(size=16)
bg = "#141720"
ref_name = {"s1": "pose_s1", "s2": "pose_s2", "s3": "pose_s3", "a1": "pose_a1"}.get(
    mode, "hero_vfx"
)
ref = Image.open(args.ref / (ref_name + ".webp")).convert("RGB")
hero = Image.open(args.ref / "hero_vfx.webp").convert("RGB")
skin = Image.open(args.ref / "hands.webp").convert("RGB")
layout = Image.new("RGB", (1152, 490), bg)
draw = ImageDraw.Draw(layout)
draw.text((12, 7), args.label, font=font, fill="white")
layout.paste(ref.resize((384, 384), Image.Resampling.LANCZOS), (0, 64))
for x, title in enumerate(
    ["Approved " + ref_name, "HD   1x", "Legacy   native pixels"]
):
    draw.text((384 * x + 12, 36), title, font=font, fill="#a8d9ff")
plate = Image.new("RGB", (456, 146), bg)
for x, crop in enumerate(
    [
        skin.crop((90, 570, 430, 980)),
        hero.crop((634, 188, 840, 394)),
        hero.crop((242, 388, 448, 594)),
    ]
):
    crop.thumbnail((146, 146), Image.Resampling.LANCZOS)
    plate.paste(crop, (8 + x * 150, 0))
frames = []
step = 256 / (25 * args.speed)
for i, (record, (x, y, w, h, raw)) in enumerate(zip(metrics["frames"], legacy)):
    assert abs(record["t"] - (0.64 + i * step)) < 0.0002
    frame = layout.copy()
    frame.paste(Image.open(run / Path(record["png"]).name).convert("RGB"), (384, 64))
    pixels = np.frombuffer(raw, np.uint8).reshape(h, w)
    canvas = np.full((384, 384, 3), [50, 52, 62], np.uint8)
    yy, xx = np.nonzero(pixels)
    xx, yy = xx + 192 + x, yy + 288 + y
    assert xx.min() >= 0 and yy.min() >= 0 and xx.max() < 384 and yy.max() < 384
    canvas[yy, xx] = pal[pixels[pixels != 0]]
    frame.paste(Image.fromarray(canvas), (768, 64))
    ImageDraw.Draw(frame).text(
        (12, 456),
        f"{mode.upper()}   {metrics['clip']}   key {key}   frame {i:02}   {i * step:.3f} s",
        font=font,
        fill="white",
    )
    frames.append(frame)
durations = [
    10 * (round((i + 1) * step * 100) - round(i * step * 100))
    for i in range(len(frames))
]
frames[0].save(
    run / "comparison.gif",
    save_all=True,
    append_images=frames[1:],
    duration=durations,
    loop=0,
)
event = {"a1": 4, "s1": 6, "s2": 5, "s3": 5}.get(mode, 0)
still = Image.new("RGB", (1152, 656), bg)
still.paste(frames[event])
still.paste(plate, (380, 500))
ImageDraw.Draw(still).text(
    (12, 545), "Approved skin and hero hand details", font=font, fill="white"
)
still.save(run / "comparison.png")
with Image.open(run / "comparison.gif") as gif:
    assert gif.n_frames == len(frames)
    for i, frame in enumerate(frames):
        gif.seek(i)
        assert gif.info["duration"] == durations[i]
        error = abs(np.asarray(gif.convert("RGB"), dtype=float) - np.asarray(frame))
        assert error.mean() < 3, (i, error.mean())
print(run, len(frames), sum(durations), "ms decoded")

"""Art for the inventory Cosmetics tab, pre-rendered as the stock Chronicle ships its reward animations
(PANEL\\Chronicle\\RewardAnims: 30 fps flipbook sprites). It is derived from Blizzard art, so it is not in git
(.gitignore): like the 2.5D maps (#2418), the release workflow renders it into files/data on the owner's runner and the
release package carries it. Players get finished sprites and run nothing. install.ps1 runs it for every dev install.

- One animated preview per row of data/global/excel/d2rloader/core-rules/cosmetics.txt: the row's effect (Effect, on
  Unit with Attr when given) drawn alone by the toolkit's offline effect renderer (AssetKit `python -m assetkit.view
  fx`) from the mod's files and the game's CASC, FRAMES frames looped at FPS. Each frame shows the whole effect centred
  on a dark vignette. A grey twin shows an option that can be locked (a row with a Requirement).
- A row without an Effect (None) gets a still "no effect" tile: the vignette and a circle with a slash.
- A row whose Effect is a stock sprite (data:...) is D2R's own Chronicle reward: the game draws its animation as it is,
  so only its grey still is made here, one per class when the name ends in _ (the stock panel's per-class art).
- The backdrop: the stone of the PD2R inventory background inside the border and corners of the stock Chronicle
  rewards panel (Chronicle_RewardsMenu_BG), with the inner shadow that panel throws.
- The scroll track: the stock Chronicle rewards scroll track (Rewards_ScrollBar), cut to the picker's height.
- The header tab underline (drawn in code).
- The legacy view's DC6 twins (LEGACY, in the colours all five act palettes share): the backdrop, the reward slot at the card size, the
  toggle beside the padlock, and one still per preview (its middle frame). D2R has no legacy reward animations, so the
  stock Chronicle rows get their still at the stock path (PANEL\\Chronicle\\RewardAnims), which only legacy reads as DC6.

The finished art (panel-<key>) and each effect's render (<preview>-<key>) are kept once per set of inputs in
PD2R_CACHE\\cosmetics, else .cache/cosmetics: the game build, the renderer, the mod's effect files and the options, never
a folder's path (#3499). A run whose art exists only copies it; the newest KEEP of each name stay. Rendering needs numpy,
Pillow, the toolkit and its AssetKit renderer (a GPU). Run: py -3 tools/cosmetics_art.py --game <D2R folder>
"""
from __future__ import annotations

import argparse
import contextlib
import csv
import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import angelic_footsteps  # noqa: E402
import angelic_wings  # noqa: E402
import genesis_footsteps  # noqa: E402
import pd2_strings  # noqa: E402
import pd2_table  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / "files/data"
TABLE = DATA / "global/excel/d2rloader/core-rules/cosmetics.txt"
INVENTORY = DATA / "hd/global/ui/panel/pd2r/inventory_background.sprite"
CHRONICLE = "data:data/hd/global/ui/panel/chronicle/chronicle_rewardsmenu_bg.sprite"
SCROLLBAR = "data:data/hd/global/ui/panel/chronicle/rewards_scrollbar.sprite"
TRACK = 672  # CosmeticsPickerTrack height in the inventory layouts
PANEL = "hd/global/ui/panel/pd2r"
CACHE = Path(os.environ["PD2R_CACHE"]) / "cosmetics" if os.environ.get("PD2R_CACHE") else ROOT / ".cache/cosmetics"
KEEP = 3  # finished sets, and renders of each effect, kept in CACHE
EFFECTS = ("hd/vfx", "hd/overlays", "hd/objects/vfx_only")  # the mod files the effect renderer reads, under DATA
GOLD = np.array([226, 182, 104], float)
BRONZE = np.array([120, 92, 60], float)
TAB = (300, 60)  # within $InGamePanelTitleRect (972 x 71)
BACKDROP = (980, 784)  # the backpack grid's area
PREVIEW = (210, 296)  # a stock Chronicle reward animation (291 x 410) at the equipped slot's 0.72: its size there
FRAMES, BLEND, FPS = 48, 12, 30  # a 1.6 s loop at the stock reward animations' 30 fps
CORNER = 72  # the Chronicle panel's border and corner ornament, in its own pixels
STONES = [(322, 165, 462, 745), (700, 470, 842, 745)]  # bare stone beside the inventory's torso slot
FOOTPRINTS = {"footsteps_silver": genesis_footsteps, "footsteps_angelic": angelic_footsteps}  # Preview -> generator
GENERATED = FOOTPRINTS | {"back_wings": angelic_wings}  # effects built at install, in the output data folder
RENDER = (700, 800)
WAKE_RENDER = (896, 800)  # allow for both moving wing tips and the drifting gold motes
SLOT = "data:data/hd/global/ui/panel/chronicle/slot_reward.sprite"
LEGACY = "global/ui/panel"
# legacy sizes, in the 320 x 502 legacy inventory (its grid: 290 x 232 at 15, 224); the layouts and tab.cpp match them
SD_BACKDROP, SD_CARD, SD_PREVIEW, SD_TOGGLE = (290, 232), (52, 73), (46, 67), (28, 28)  # legacy draws DC6 unscaled
STOCK: dict[str, np.ndarray] = {}  # the stock reward animations' stills, by preview name
CLASSES = "asnpbdiw"  # the stock per-class reward animations' letters, in class id order


def sprite(data: bytes) -> np.ndarray:
    """The first frame strip of a D2R .sprite (version 31: 40-byte header, then RGBA)."""
    w, h = int.from_bytes(data[8:12], "little"), int.from_bytes(data[12:16], "little")
    return np.frombuffer(data[40:40 + w * h * 4], np.uint8).reshape(h, w, 4).astype(float)


def rows(table: Path = TABLE) -> list[dict[str, str]]:
    with table.open(encoding="utf-8", newline="") as f:
        return [r for r in csv.DictReader(f, delimiter="\t") if r.get("Category")]


def quilt(sources: list[np.ndarray], size: tuple[int, int], patch=(96, 160), feather=30) -> np.ndarray:
    """Cover size with random flipped patches of the sources, cross-faded, so the stone shows no repeat or seam."""
    w, h = size
    rng = np.random.default_rng(7)
    acc, weight = np.zeros((h, w, 3)), np.zeros((h, w, 1))
    pw, ph = patch[0] + feather, patch[1] + feather
    def ramp(n: int) -> np.ndarray:
        return np.clip(np.minimum(np.arange(n) + 1, n - np.arange(n)) / feather, 0, 1)

    fade = (ramp(ph)[:, None] * ramp(pw)[None, :])[..., None]
    for y in range(-feather, h, patch[1]):
        for x in range(-feather, w, patch[0]):
            s = sources[rng.integers(len(sources))]
            oy, ox = rng.integers(0, s.shape[0] - ph + 1), rng.integers(0, s.shape[1] - pw + 1)
            p = s[oy:oy + ph, ox:ox + pw, :3][::rng.choice([1, -1]), ::rng.choice([1, -1])]
            y0, x0, y1, x1 = max(y, 0), max(x, 0), min(y + ph, h), min(x + pw, w)
            acc[y0:y1, x0:x1] += (p * fade)[y0 - y:y1 - y, x0 - x:x1 - x]
            weight[y0:y1, x0:x1] += fade[y0 - y:y1 - y, x0 - x:x1 - x]
    return acc / np.maximum(weight, 1e-6)


def resize(a: np.ndarray, size: tuple[int, int]) -> np.ndarray:
    return np.asarray(Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).resize(size, Image.LANCZOS), float)


def inset_frame(panel: np.ndarray, size: tuple[int, int], c: int = CORNER) -> np.ndarray:
    """The Chronicle panel's border at size: its bottom corners (the top ones carry a title band) and straight edges,
    the edges stretched along their length only."""
    w, h = size
    bl = panel[-c:, :c]
    br = panel[-c:, -c:]
    out = np.zeros((h, w, 4))
    out[-c:, :c], out[-c:, -c:] = bl, br
    out[:c, :c], out[:c, -c:] = bl[::-1], br[::-1]
    mid = panel.shape[0] // 2
    left, right = panel[mid:mid + 1, :c], panel[mid:mid + 1, -c:]
    out[c:h - c, :c] = np.repeat(left, h - 2 * c, axis=0)
    out[c:h - c, -c:] = np.repeat(right, h - 2 * c, axis=0)
    bottom = panel[-c:, panel.shape[1] // 2:panel.shape[1] // 2 + 1]
    out[-c:, c:w - c] = np.repeat(bottom, w - 2 * c, axis=1)
    out[:c, c:w - c] = np.repeat(bottom[::-1], w - 2 * c, axis=1)
    out[c:h - c, c:w - c] = panel[mid, panel.shape[1] // 2]
    return out


def opening(frame: np.ndarray, dark: float = 16) -> np.ndarray:
    """The frame's open interior: the dark region connected to its centre (scanline flood fill)."""
    lum = frame[..., :3].mean(2)
    h, w = lum.shape
    inside = np.zeros((h, w), bool)
    stack = [(h // 2, w // 2)]
    while stack:
        y, x = stack.pop()
        if inside[y, x] or lum[y, x] >= dark:
            continue
        x0 = x
        while x0 > 0 and not inside[y, x0 - 1] and lum[y, x0 - 1] < dark:
            x0 -= 1
        x1 = x
        while x1 < w - 1 and not inside[y, x1 + 1] and lum[y, x1 + 1] < dark:
            x1 += 1
        inside[y, x0:x1 + 1] = True
        for ny in (y - 1, y + 1):
            if 0 <= ny < h:
                run = (~inside[ny, x0:x1 + 1]) & (lum[ny, x0:x1 + 1] < dark)
                stack.extend((ny, x0 + int(i)) for i in np.flatnonzero(run))
    return inside


def backdrop(panel: np.ndarray, stone: np.ndarray) -> np.ndarray:
    """Stone inside the Chronicle border, shaded darker towards the border as the stock panel's recess is."""
    frame = inset_frame(panel, BACKDROP)
    inside = opening(frame)
    # distance from the border, as a blurred mask: 0 at the border, 1 some 24 pixels in
    soft = np.asarray(Image.fromarray((inside * 255).astype(np.uint8)).resize(
        (BACKDROP[0] // 8, BACKDROP[1] // 8), Image.BILINEAR).resize(BACKDROP, Image.BICUBIC), float) / 255
    shade = (0.35 + 0.65 * np.clip((soft - 0.5) * 2, 0, 1))[..., None]
    out = frame.copy()
    charcoal = (stone.mean() + (stone - stone.mean()) * 0.55) * 0.72  # the stone, quieter and darker
    out[inside, :3] = (charcoal * shade)[inside]
    out[..., 3] = 255
    return out


def digest(files: list[Path], *parts: bytes, base: Path) -> str:
    """A key over the files' names below base and their bytes, and over parts."""
    h = hashlib.sha1()
    for part in [*parts, *(b for f in sorted(files) for b in (f.relative_to(base).as_posix().encode(), f.read_bytes()))]:
        h.update(b"%d:" % len(part) + part)
    return h.hexdigest()[:16]


def renderer(game: Path, toolkit: Path) -> bytes:
    """The game build and AssetKit's code: what every render depends on besides the mod's files."""
    kit = toolkit / "assetkit"
    code = [f for f in kit.rglob("*") if f.suffix in (".py", ".wgsl", ".json")
            and f.relative_to(kit).parts[0] not in ("monster3d", "signoff")]
    if not code:
        raise FileNotFoundError(f"no AssetKit in {toolkit}")
    return digest(code, (game / ".build.info").read_bytes(), base=kit).encode()


def effect_files(data: Path) -> list[Path]:
    """The mod's own effect files; not the ones generated here, which follow from the game build and their scripts."""
    made = {data / g.TARGET.removeprefix("data/") for g in GENERATED.values()}
    return [f for folder in EFFECTS for f in (data / folder).rglob("*") if f.is_file() and f not in made]


def cached(name: str, key: str, make, cache: Path) -> Path:
    """The folder cache/<name>-<key>, made by make(folder) when it is not there. It appears only when complete."""
    entry = cache / f"{name}-{key}"
    if not (entry / "done").is_file():
        cache.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(prefix="tmp.", dir=cache) as tmp:
            made = Path(tmp) / "made"
            made.mkdir()
            make(made)
            (made / "done").touch()
            try:
                made.rename(entry)
            except OSError:  # another run finished the same art first
                if not (entry / "done").is_file():
                    raise
    os.utime(entry / "done")  # last used, for prune
    return entry


def prune(cache: Path, keep: int = KEEP) -> None:
    """Remove all but the last used entries of each name. One that cannot be removed now goes on a later run."""
    names: dict[str, list[tuple[float, Path]]] = {}
    for done in cache.glob("*/done"):
        if m := re.fullmatch(r"(.+)-[0-9a-f]{16}", done.parent.name):
            names.setdefault(m[1], []).append((done.stat().st_mtime, done.parent))
    for entries in names.values():
        for _, old in sorted(entries, reverse=True)[keep:]:
            with contextlib.suppress(OSError):  # in use
                shutil.rmtree(old.rename(cache / f"tmp.{old.name}"), ignore_errors=True)  # never leave half an entry
    for left in cache.glob("tmp.*"):  # a killed run's, or files that were in use
        if left.stat().st_mtime < time.time() - 86400:
            shutil.rmtree(left, ignore_errors=True)


def render(row: dict[str, str], game: Path, toolkit: Path, cache: Path = CACHE, *, data: Path = DATA,
           code: bytes) -> list[np.ndarray]:
    """FRAMES + BLEND frames of the row's effect at the game camera, 1/FPS apart, from AssetKit's effect
    renderer (cached by its inputs; code is renderer()'s). No ground, so nothing cuts the effect's lower half, and a field wide enough
    that the effect stays inside it."""
    # Black Invader and Genesis darken their backdrop. Use a neutral midtone so tone mapping keeps its smoky rim and translucent centre.
    canvas = WAKE_RENDER if row["Preview"] == "portal_wake" else RENDER
    footprint = row["Preview"] == "footsteps_silver"
    dark = footprint or row["Preview"] == "portal_invader"
    args = [row["Effect"], "--ground", "none", "--bg", "#85898b" if dark else "#000000", "--t", "0.08" if row["Preview"] in FOOTPRINTS else "2.0", "--frames", str(FRAMES + BLEND),
            "--dt", f"{1 / FPS:.6f}", "--size", "x".join(map(str, canvas)), "--scale", "1.5"]
    if row.get("Unit"):
        args += ["--unit", row["Unit"]]
    if row.get("Attr"):
        args += ["--attr", row["Attr"]]
    effect = data / row["Effect"].removeprefix("data/")
    roots = [arg for root in dict.fromkeys((data, DATA)) for arg in ("--root", f"mod={root}")] + ["--root", f"casc={game}"]
    # an effect reads its own .particles and any of the mod's textures and definitions
    key = digest([f for f in effect_files(DATA) if f.suffix != ".particles"], "\0".join(args).encode(),
                 code, effect.read_bytes() if effect.is_file() else b"", base=DATA)
    out = cached(row["Preview"], key, lambda folder: subprocess.run(
        [sys.executable, "-m", "assetkit.view", "fx", *args, *roots, "--out", str(folder)], cwd=toolkit, check=True,
        stdout=subprocess.DEVNULL), cache)
    frames = []
    for png in sorted(out.glob("*_t*.png")):
        rgba = np.asarray(Image.open(png).convert("RGBA"), float)
        rgb = rgba[..., :3] * rgba[..., 3:] / 255
        # Silver Smoke needs both signs of the contrast against the neutral plate.
        if footprint:
            frames.append(rgb[0, 0] - rgb)
        else:
            frames.append(np.maximum(rgb[0, 0] - rgb, 0) if dark else rgb)
    if len(frames) != FRAMES + BLEND:
        raise ValueError(f"{row['Preview']}: {len(frames)} frames rendered, expected {FRAMES + BLEND}")
    for f in frames:
        if np.abs(f[[0, -1]]).max() > 1 or np.abs(f[:, [0, -1]]).max() > 1:
            raise ValueError(f"{row['Preview']}: the effect reaches the edge of its {canvas} render; widen the canvas")
    return frames


def loop(frames: list[np.ndarray], n: int = FRAMES, blend: int = BLEND) -> list[np.ndarray]:
    """n frames that loop without a jump: the first blend frames cross-fade from frames n.. into frames 0.."""
    return [frames[i] if i >= blend else frames[n + i] * (1 - i / blend) + frames[i] * (i / blend) for i in range(n)]


def vignette() -> np.ndarray:
    pw, ph = PREVIEW
    yy, xx = np.mgrid[0:ph, 0:pw]
    r = np.hypot((xx - pw / 2) / (pw * 0.62), (yy - ph * 0.55) / (ph * 0.62))
    return np.array([26, 22, 19]) * np.clip(1 - r, 0, 1)[..., None] ** 1.4 + np.array([6, 5, 5])


def nothing(radius: float = 52, width: float = 7) -> np.ndarray:
    """The None tile: the empty vignette with a bronze circle and slash, the usual "no" sign."""
    pw, ph = PREVIEW
    yy, xx = np.mgrid[0:ph, 0:pw]
    dx, dy = xx - pw / 2, yy - ph * 0.5
    d = np.hypot(dx, dy)
    ring = np.clip(width / 2 + 1 - np.abs(d - radius), 0, 1)
    slash = np.clip(width / 2 + 1 - np.abs(dx - dy) / np.sqrt(2), 0, 1) * (d < radius)
    a = np.maximum(ring, slash)[..., None]
    return np.dstack([vignette() * (1 - a) + BRONZE * 1.4 * a, np.full((ph, pw), 255.0)])


def stock_still(data: bytes) -> np.ndarray:
    """The middle frame of a stock reward animation, at the preview's size, over black as the panel draws it."""
    from modkit import images
    _, _, fw, width, height, *_ = images.SPRITE_HEAD.unpack_from(data)
    frames = width // fw
    rgba = np.frombuffer(data[images.SPRITE_HEAD.size:images.SPRITE_HEAD.size + width * height * 4], np.uint8)
    f = rgba.reshape(height, width, 4)[:, fw * (frames // 2):fw * (frames // 2 + 1)].astype(float)
    return np.dstack([resize(f[..., :3] * f[..., 3:] / 255, PREVIEW), np.full(PREVIEW[::-1], 255.0)])


def slate() -> np.ndarray:
    """Stationary, low-contrast clouds and grain behind the black portal, shared by the entire loop."""
    w, h = PREVIEW
    rng = np.random.default_rng(3522)
    light = np.zeros((h, w))
    for scale, contrast in ((64, 14), (30, 9), (12, 5), (5, 3), (1, 2)):
        noise = rng.normal(128, contrast, (h // scale, w // scale))
        light += resize(noise, PREVIEW) - 128
    return np.clip(light, -35, 35)[..., None] + np.array([78, 94, 105])


def frame_effects(frames: list[np.ndarray], fill: float = 0.88, *, dark: bool = False) -> list[np.ndarray]:
    """The whole effect, faint glow included, centred in a Chronicle-shaped preview on a dark vignette: scaled to fit
    within fill of the slot each way over all frames alike, never cropped."""
    ys, xs = np.nonzero(np.max([np.abs(f).max(2) for f in frames], axis=0) > 1)
    if not len(ys):
        raise ValueError("the render is empty")
    y0, y1, x0, x1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1
    pw, ph = PREVIEW
    k = fill * min(ph / (y1 - y0), pw / (x1 - x0))
    size = (max(1, round((x1 - x0) * k)), max(1, round((y1 - y0) * k)))
    back = slate() if dark else vignette()
    cy, cx = (ph - size[1]) // 2, (pw - size[0]) // 2
    out = []
    for f in frames:
        o = back.copy()
        tile = o[cy:cy + size[1], cx:cx + size[0]]
        crop = f[y0:y1, x0:x1]
        effect = resize(crop, size)
        if dark:
            tile *= 1 - effect / np.array([133, 137, 139])
            if crop.min() < 0:
                tile += resize(-crop, size)  # resize clamps to unsigned pixels, so add the glow separately
        else:
            tile += effect
        out.append(np.dstack([np.clip(o, 0, 255), np.full((ph, pw), 255.0)]))
    return out


def frame_effect(effect: np.ndarray, fill: float = 0.88) -> np.ndarray:
    return frame_effects([effect], fill)[0]


def locked(a: np.ndarray) -> np.ndarray:
    """The same picture in grey, its contrast kept so the effect still reads."""
    grey = a[..., :3] @ np.array([0.3, 0.59, 0.11])
    lo, hi = np.percentile(grey, (1, 99.7))
    grey = np.clip((grey - lo) / max(hi - lo, 1), 0, 1) ** 1.05 * 215 + 6
    return np.dstack([grey, grey, grey, a[..., 3]])


def underline(w: int, h: int, colour: np.ndarray, alpha: float) -> np.ndarray:
    a = np.zeros((h, w, 4))
    fade = np.clip(1 - np.abs(np.arange(w) - w / 2) / (w / 2), 0, 1) ** 0.6
    a[h - 5:h - 2, :, :3] = colour
    a[h - 5:h - 2, :, 3] = 255 * alpha * fade
    return a


def strip(parts: list[np.ndarray]) -> tuple[int, int, bytes]:
    s = np.clip(np.concatenate(parts, axis=1), 0, 255).astype(np.uint8)
    return s.shape[1], s.shape[0], s.tobytes()


def track(bar: np.ndarray, height: int = TRACK, cap: int = 60) -> np.ndarray:
    """The stock track at another height: its end caps kept, its uniform middle shortened."""
    return np.concatenate([bar[:height - cap], bar[-cap:]])


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--game", required=True, type=Path, help="the D2R folder whose CASC holds the stock files")
    ap.add_argument("--out", type=Path, default=DATA, help="the data folder to write (default: files/data)")
    ap.add_argument("--table", type=Path, default=TABLE, help="the options table (default: the shipped one)")
    ap.add_argument("--toolkit", type=Path, default=None)
    a = ap.parse_args()
    pd2_strings.modkit()
    from modkit import casc, dc6, images
    toolkit = a.toolkit or pd2_table.toolkit(ROOT)
    os.environ.setdefault("MODKIT_CASCLIB", str(toolkit / "build/CascLib/Release/CascLib.dll"))
    code = renderer(a.game, toolkit)
    scripts = [Path(m.__file__).read_bytes() for m in (sys.modules[__name__], *GENERATED.values(), casc, dc6, images)]
    key = digest([*effect_files(DATA), INVENTORY], code, a.table.read_bytes(), *scripts, base=DATA)
    art = cached("panel", key, lambda folder: draw(folder, a.game, toolkit, a.table, code), CACHE)
    shutil.copytree(art, a.out, dirs_exist_ok=True, ignore=shutil.ignore_patterns("done"))
    verify_generated_art(a.out)
    with contextlib.suppress(OSError):  # another install may prune the same entries
        prune(CACHE)
    print(f"cosmetics art: {art} -> {a.out}")


def draw(data_out: Path, game: Path, toolkit: Path, table: Path, code: bytes) -> None:
    """Render the whole set, HD and legacy, into the data folder data_out."""
    from modkit import casc, images
    storage = casc.Storage(game)
    try:
        for generator in GENERATED.values():
            generator.build(storage, data_out)
        angelic_wings.preview(storage, data_out.parent / "wings-preview")
        panel = sprite(storage.read(CHRONICLE))
        bar = sprite(storage.read(SCROLLBAR))
        slot = storage.read(SLOT)
        pals = [storage.read(f"data:data/global/palette/act{n}/pal.dat") for n in range(1, 6)]
        stills = {}
        for row in rows(table):
            if row["Effect"].startswith("data:"):
                for letter in CLASSES if row["Preview"].endswith("_") else [""]:
                    effect = row["Effect"].replace("_.sprite", f"_{letter}.sprite") if letter else row["Effect"]
                    stills[row["Preview"] + letter] = stock_still(storage.read(effect))
        STOCK.update(stills)
    finally:
        storage.close()
    inv = sprite(INVENTORY.read_bytes())
    stone = quilt([inv[y0:y1, x0:x1] for x0, y0, x1, y1 in STONES], BACKDROP)
    out = data_out / PANEL
    out.mkdir(parents=True, exist_ok=True)
    tw, th = TAB
    art = {
        "cosmetics_tab": (strip([underline(tw, th, BRONZE, 0.35), underline(tw, th, GOLD, 0.6),
                                 underline(tw, th, GOLD, 1.0)]), tw, 3),  # 0 inactive, 1 hovered, 2 active
        "cosmetics_backdrop": (strip([backdrop(panel, stone)]), BACKDROP[0], 1),
        "cosmetics_track": (strip([track(bar)]), bar.shape[1], 1),
    }
    for preview, still in stills.items():  # the game draws the stock animation itself; ours is its locked still
        art[f"cosmetics_preview_{preview}_locked"] = (strip([locked(still)]), PREVIEW[0], 1)
    for row in rows(table):
        name = "cosmetics_preview_" + row["Preview"]
        if name in art or row["Effect"].startswith("data:"):
            continue
        if not row["Effect"]:
            art[name] = (strip([nothing()]), PREVIEW[0], 1)
            if row["Requirement"]:  # a Season Challenges placeholder reward: shown locked
                art[name + "_locked"] = (strip([locked(nothing())]), PREVIEW[0], 1)
            continue
        footprint = row["Preview"] in FOOTPRINTS
        data = data_out.parent / "wings-preview" if row["Preview"] == "back_wings" else data_out if row["Preview"] in GENERATED else DATA
        frames = render(row, game, toolkit, data=data, code=code)
        # A print is a short burst. Replay it twice, starting on a visible frame for the legacy still.
        animation = frames[:FRAMES // 2] * 2 if footprint else loop(frames)
        colour = strip(frame_effects(animation, dark=row["Preview"] in ("footsteps_silver", "portal_invader")))
        art[name] = (colour, PREVIEW[0], FRAMES)
        if not row["Requirement"]:
            continue  # always available, never shown locked
        grey = locked(np.frombuffer(colour[2], np.uint8).reshape(colour[1], colour[0], 4).astype(float))
        art[name + "_locked"] = (strip([grey]), PREVIEW[0], FRAMES)
    for name, (img, fw, n) in art.items():
        images.write_sprite(out / f"{name}.sprite", img, fw, n)
    print(f"cosmetics art: {len(art)} sprites in {out}")
    print(f"cosmetics art: {legacy(data_out, art, slot, pals)} legacy DC6 in {data_out / LEGACY}")
    verify_generated_art(data_out)


def verify_generated_art(data: Path) -> None:
    required = []
    for preview, generator in GENERATED.items():
        required.append(data / generator.TARGET.removeprefix("data/"))
        for suffix in ("", "_locked"):
            name = f"cosmetics_preview_{preview}{suffix}"
            required.extend((data / PANEL / f"{name}.sprite", data / LEGACY / "pd2r" / f"{name}.dc6"))
    for path in required:
        if not path.is_file() or not path.stat().st_size:
            raise FileNotFoundError(f"Missing or empty generated cosmetic asset: {path}")


# Tracked cosmetic files (data/-relative globs over files/data) that a package carries byte for byte: one missing, or
# shadowed by a stale generated/data copy, fails the package check (#3543). Each pattern must match in the source.
SHIPPED = ("global/excel/d2rloader/core-rules/cosmetics.txt", "global/ui/layouts/hudmessagepanelhd.json",
           "global/ui/layouts/core-rules/CosmeticsPanelhd.json", "global/ui/layouts/controller/core-rules/CosmeticsPanelhd.json",
           "global/ui/layouts/playerinventory*layout*.json", f"{PANEL}/member_*.sprite",
           "hd/overlays/common/angelic_wings.json", "hd/missiles/missiles.json", "hd/missiles/*_footprint.json",
           "hd/objects/vfx_only/town_portal.json", "hd/objects/vfx_only/portal_permanent.json",
           "hd/vfx/particles/objects/vfx_only/town_portal/*.particles", "hd/vfx/textures/archangels_wake/*.texture")
# Display-only rows the plugin finds by index (cosmetic_aura.h, chronicle.h): table, name column, name, *ID (None: by name)
INDEXED = (("states", "state", "genesisfootsteps", 291), ("states", "state", "angelicfootsteps", 292),
           ("states", "state", "angelicwings", 293), ("missiles", "Missile", "genesisfootprint", 1128),
           ("missiles", "Missile", "angelicfootprint", 1129), ("overlay", "overlay", "angelic_wings", None))
RETIRED = {("portal", "2")}  # the Angelic Portal (#3537): its stored value reads as the default, never offered again


def package_art(table_rows: list[dict[str, str]]) -> set[str]:
    """The data/-relative picker art main() renders for these rows, locked twins and legacy stills included."""
    names = {"cosmetics_backdrop"}
    hd_only = {"cosmetics_tab", "cosmetics_track"}
    legacy_only = {"cosmetics_card", "cosmetics_toggle"}
    stock = set()
    for row in table_rows:
        if row["Effect"].startswith("data:"):  # D2R's own reward: only our grey still, per class when the name ends in _
            for letter in CLASSES if row["Preview"].endswith("_") else [""]:
                names.add(f"cosmetics_preview_{row['Preview']}{letter}_locked")
                stock.add(f"chroniclereward_{(row['Preview'] + letter)[len('chronicle_'):]}")
            continue
        names.add(f"cosmetics_preview_{row['Preview']}")
        if row["Requirement"]:
            names.add(f"cosmetics_preview_{row['Preview']}_locked")
    # modkit.images.write_sprite emits both texture qualities for each HD control and preview.
    return ({f"{PANEL}/{n}{suffix}.sprite" for n in names | hd_only for suffix in ("", ".lowend")}
            | {f"{LEGACY}/pd2r/{n}.dc6" for n in names | legacy_only}
            | {f"{LEGACY}/chronicle/rewardanims/{n}.dc6" for n in stock})


def package_problems(data: Path, source: Path = DATA) -> list[str]:
    """Why the data folder of a built or staged package (out/data, or <mod>.mpq/data) lacks or conflicts with the
    cosmetics of source (files/data, after cosmetics_art.py rendered into it). Empty when it is complete."""
    problems = []
    for pattern in SHIPPED:
        matched = sorted(source.glob(pattern))
        if not matched:
            problems.append(f"source has no {pattern}")
        for path in matched:
            rel = path.relative_to(source).as_posix()
            if not (data / rel).is_file() or (data / rel).read_bytes() != path.read_bytes():
                problems.append(f"missing or different from the source: {rel}")
    table = data / TABLE.relative_to(DATA)
    if not table.is_file():
        return problems + [f"no {TABLE.name}"]
    table_rows = rows(table)
    choices = [(r["Category"], r["Choice"]) for r in table_rows]
    previews = [r["Preview"] for r in table_rows if r["Preview"] != "none"]
    problems += [f"duplicate choice {c}" for c in sorted({c for c in choices if choices.count(c) > 1})]
    problems += [f"duplicate preview {p}" for p in sorted({p for p in previews if previews.count(p) > 1})]
    problems += [f"retired choice offered again: {c}" for c in sorted(RETIRED & set(choices))]
    generated = {g.TARGET.removeprefix("data/") for g in GENERATED.values()}
    expected = package_art(table_rows)
    for rel in sorted(generated | expected):
        if not (data / rel).is_file() or not (data / rel).stat().st_size:
            problems.append(f"missing or empty: {rel}")
    for pattern in (f"{PANEL}/cosmetics_preview_*.sprite", f"{LEGACY}/pd2r/cosmetics_preview_*.dc6"):
        problems += [f"stale picker art without a row: {p.relative_to(data).as_posix()}" for p in sorted(data.glob(pattern))
                     if p.relative_to(data).as_posix() not in expected]
    for bank in ("global/excel", "global/excel/base"):  # base: the Classic/LoD bank (mirror_base_bank.py)
        for name, column, key, index in INDEXED:
            path = data / bank / f"{name}.txt"
            if not path.is_file():
                problems.append(f"no {bank}/{name}.txt")
                continue
            with path.open(encoding="latin-1", newline="") as f:
                found = [(i, r) for i, r in enumerate(csv.DictReader(f, delimiter="\t"))
                         if r[column] == key or (index is not None and r.get("*ID") == str(index))]
            if index is None and len(found) != 1:
                problems.append(f"{bank}/{name}.txt: {key} on {len(found)} rows, not 1")
            elif index is not None and [(i, r[column], r["*ID"]) for i, r in found] != [(index, key, str(index))]:
                problems.append(f"{bank}/{name}.txt: {key} is not the one row {index}")
    return problems


def legacy(data: Path, art: dict, slot: bytes, pals: list[bytes]) -> int:
    """The legacy view's DC6 files from the HD art: each sprite's middle frame, sized for the legacy inventory."""
    from modkit import dc6, images
    # legacy UI art draws with the current act's palette: only the colours every act shares are used
    acts = [dc6.palette(p) for p in pals]
    pal = [c if all(a[i] == c for a in acts) else acts[0][1] for i, c in enumerate(acts[0])]
    def frame(name: str) -> np.ndarray:
        (w, h, raw), fw, n = art[name]
        return np.frombuffer(raw, np.uint8).reshape(h, w, 4)[:, fw * (n // 2):fw * (n // 2 + 1)].astype(float)
    def enc(a: np.ndarray, size: tuple[int, int]):
        return dc6.encode((*size, np.clip(resize(a, size), 0, 255).astype(np.uint8).tobytes()), pal)
    _, _, fw, width, height, *_ = images.SPRITE_HEAD.unpack_from(slot)
    slots = np.frombuffer(slot[images.SPRITE_HEAD.size:images.SPRITE_HEAD.size + width * height * 4], np.uint8)
    slots = slots.reshape(height, width, 4).astype(float)
    normal, gold = slots[:, :fw], slots[:, fw:2 * fw]  # frame 0 the slot, frame 1 its gold hover frame
    icon = np.full((*SD_TOGGLE[::-1], 4), 255.0)
    icon[..., :3] = resize(frame("cosmetics_preview_portal_default")[..., :3], SD_TOGGLE)
    border = np.zeros(SD_TOGGLE[::-1], bool)
    border[[0, -1], :] = border[:, [0, -1]] = True
    icon[border, :3] = GOLD * 0.8
    pressed = icon.copy()
    pressed[..., :3] *= 0.65
    half = SD_BACKDROP[0] // 2
    back = np.ascontiguousarray(np.clip(resize(frame("cosmetics_backdrop"), SD_BACKDROP), 0, 255).astype(np.uint8))
    files = {
        # two halves, as stock legacy panels split their art into frames under 256 px (a GridImageWidget)
        "pd2r/cosmetics_backdrop": [dc6.encode((half, SD_BACKDROP[1], back[:, k * half:(k + 1) * half].tobytes()), pal)
                                    for k in (0, 1)],
        "pd2r/cosmetics_card": [enc(normal, SD_CARD), enc(gold, SD_CARD)],
        "pd2r/cosmetics_toggle": [enc(icon, SD_TOGGLE), enc(pressed, SD_TOGGLE)],
    }
    for name in art:
        if name.startswith("cosmetics_preview_"):
            files[f"pd2r/{name}"] = [enc(frame(name), SD_PREVIEW)]
    for row in rows():
        if row["Effect"].startswith("data:"):  # the stock animation's still, unlocked, where legacy looks for it
            for letter in CLASSES if row["Preview"].endswith("_") else [""]:
                name = row["Preview"] + letter
                files[f"chronicle/rewardanims/chroniclereward_{name[len('chronicle_'):]}"] = [enc(STOCK[name], SD_PREVIEW)]
    for name, frames in files.items():
        path = data / LEGACY / f"{name}.dc6"
        path.parent.mkdir(parents=True, exist_ok=True)
        dc6.write(path, frames)
    return len(files)


if __name__ == "__main__":
    main()

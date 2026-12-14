"""Art for the inventory Cosmetics tab prototype: header tabs, option buttons, the selection frame and the backdrop.

Drawn in code from D2R's UI gold and bronze on dark stone, like tools/make_inventory_lock.py's tones. No source art.
Needs numpy. Run: py -3 tools/make_cosmetics_tab_art.py
"""
from pathlib import Path

import numpy as np

import pd2_art

ROOT = Path(__file__).resolve().parents[1]
PANEL = ROOT / "files/data/hd/global/ui/panel/pd2r"
GOLD = np.array([226, 182, 104], float)
BRONZE = np.array([120, 92, 60], float)
STONE = np.array([22, 19, 16], float)
TAB = (300, 60)  # within $InGamePanelTitleRect (972 x 71)
OPTION = (210, 56)  # four fit across the 980 wide grid
BACKDROP = (490, 392)  # drawn at scale 2 over the 10 x 8 grid of 98 unit cells (980 x 784)


def plate(w: int, h: int, fill: float, edge: np.ndarray, glow: float = 0.0, seed: int = 0) -> np.ndarray:
    """A stone plate with a bevelled border: light from the top-left, as the lock's face."""
    rng = np.random.default_rng(seed)
    a = np.zeros((h, w, 4), float)
    a[..., :3] = STONE * (0.85 + 0.15 * rng.random((h, w, 1)))
    a[..., 3] = 255 * fill
    yy, xx = np.mgrid[0:h, 0:w]
    d = np.minimum.reduce([xx, yy, w - 1 - xx, h - 1 - yy])
    border = d < 3
    a[border, :3] = edge * np.where((xx + yy)[border] < (w + h) / 2, 1.15, 0.7)[:, None]
    a[border, 3] = 255
    if glow:
        inner = np.clip(1 - (d - 3) / 10, 0, 1) * (d >= 3)
        a[..., :3] = a[..., :3] * (1 - glow * inner[..., None]) + GOLD * glow * inner[..., None]
    return np.clip(a, 0, 255)


def underline(w: int, h: int, colour: np.ndarray, alpha: float) -> np.ndarray:
    a = np.zeros((h, w, 4), float)
    x = np.arange(w)
    fade = np.clip(1 - np.abs(x - w / 2) / (w / 2), 0, 1) ** 0.6
    a[h - 5:h - 2, :, :3] = colour
    a[h - 5:h - 2, :, 3] = 255 * alpha * fade
    return a


def frame(w: int, h: int) -> np.ndarray:
    """Transparent centre, gold rim: drawn over the selected option."""
    a = plate(w, h, 0.0, GOLD, glow=0.0)
    yy, xx = np.mgrid[0:h, 0:w]
    d = np.minimum.reduce([xx, yy, w - 1 - xx, h - 1 - yy])
    ring = (d >= 3) & (d < 7)
    a[ring, :3] = GOLD
    a[ring, 3] = 255 * (1 - (d[ring] - 3) / 4)
    return a


def strip(frames: list[np.ndarray]) -> tuple[int, int, bytes]:
    s = np.concatenate(frames, axis=1).astype(np.uint8)
    return s.shape[1], s.shape[0], s.tobytes()


def art() -> dict[str, tuple[tuple[int, int, bytes], int, int]]:
    tw, th = TAB
    ow, oh = OPTION
    return {
        # 0 inactive, 1 hovered, 2 active
        "cosmetics_tab": (strip([underline(tw, th, BRONZE, 0.35), underline(tw, th, GOLD, 0.6),
                                 underline(tw, th, GOLD, 1.0)]), tw, 3),
        # 0 normal, 1 hovered, 2 pressed, 3 locked (disabled)
        "cosmetics_option": (strip([plate(ow, oh, 0.92, BRONZE, seed=1), plate(ow, oh, 0.92, GOLD, 0.25, seed=1),
                                    plate(ow, oh, 0.95, GOLD, 0.45, seed=1), plate(ow, oh, 0.6, BRONZE * 0.45, seed=1)]),
                             ow, 4),
        "cosmetics_selected": (strip([frame(ow, oh)]), ow, 1),
        "cosmetics_backdrop": (strip([plate(*BACKDROP, 0.94, BRONZE, seed=2)]), BACKDROP[0], 1),
    }


def main() -> None:
    images = pd2_art.modkit()[2]
    for name, (img, fw, n) in art().items():
        images.write_sprite(PANEL / f"{name}.sprite", img, fw, n)
        print(f"wrote {name} and its lowend twin ({n} frames)")


if __name__ == "__main__":
    main()

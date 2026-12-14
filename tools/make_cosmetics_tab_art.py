"""Art for the inventory Cosmetics tab prototype: the header tabs, the backdrop and the locked-icon dimmer.
The picker cells reuse the stash slot art (stash_base_slot, stash_base_select) and existing item icons.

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
DIM = 94  # one stash_base_slot cell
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


def strip(frames: list[np.ndarray]) -> tuple[int, int, bytes]:
    s = np.concatenate(frames, axis=1).astype(np.uint8)
    return s.shape[1], s.shape[0], s.tobytes()


def art() -> dict[str, tuple[tuple[int, int, bytes], int, int]]:
    tw, th = TAB
    return {
        # 0 inactive, 1 hovered, 2 active
        "cosmetics_tab": (strip([underline(tw, th, BRONZE, 0.35), underline(tw, th, GOLD, 0.6),
                                 underline(tw, th, GOLD, 1.0)]), tw, 3),
        "cosmetics_dim": (strip([np.dstack([np.zeros((DIM, DIM, 3)), np.full((DIM, DIM), 150.0)])]), DIM, 1),
        "cosmetics_backdrop": (strip([plate(*BACKDROP, 0.94, BRONZE, seed=2)]), BACKDROP[0], 1),
    }


def main() -> None:
    images = pd2_art.modkit()[2]
    for name, (img, fw, n) in art().items():
        images.write_sprite(PANEL / f"{name}.sprite", img, fw, n)
        print(f"wrote {name} and its lowend twin ({n} frames)")


if __name__ == "__main__":
    main()

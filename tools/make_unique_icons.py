"""HD inventory icons for PD2 uniques, from merge/art/unique-icons/<Name>.png.

Per PNG: the unique is the uniques.json key of the file name, lower case (Achilles_Strike.png -> achilles_strike).
The picture is fitted to its base item's inventory footprint (FOOTPRINT px per cell, the canvas D2R's HD inventory
art uses): scaled to fit if it is not already that size, keeping its proportions, and centred on a transparent canvas.
It is written as files/data/hd/global/ui/items/<weapon|armor|misc>/<folder>/unique_<key>.sprite plus its .lowend twin,
<folder> being the one the unique's current art sits in, and the unique's normal, uber and ultra entries in
files/data/hd/items/uniques.json are pointed at it. uniques.json is edited in place, as text, so its layout stays as it is.
D2R draws a dropped item from its asset's unit file, data/hd/items/<category>/<asset>.json, so each icon also gets one: a
copy of its base item's (items.json), read from the game's CASC. The unique then drops with its base item's model.
Rerunning is safe: the result is the same.

Needs Pillow, the toolkit (modkit, CascLib) and a D2R install, which is only read.
Run from the repository root: py -3 tools/make_unique_icons.py --game <D2R folder>
Then: py -3 -m unittest discover -s tools/tests -p test_unique_icons.py
"""
from __future__ import annotations

import argparse
import csv
import json
import re
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
ART = ROOT / "merge/art/unique-icons"
DATA = ROOT / "files/data"
EXCEL = DATA / "global/excel"
UNIQUES_JSON = DATA / "hd/items/uniques.json"
ITEMS_HD = DATA / "hd/global/ui/items"
UNITS_HD = DATA / "hd/items"
FOOTPRINT = 98  # px per inventory cell
BASE_TABLES = {"weapons.txt": "weapon", "armor.txt": "armor", "misc.txt": "misc"}


def key_of(png: Path) -> str:
    return png.stem.lower()


def rows(table: str) -> list[dict[str, str]]:
    with open(EXCEL / table, encoding="latin-1", newline="") as f:  # as tools/tests/data_tables.py reads them
        return list(csv.DictReader(f, delimiter="\t"))


def bases() -> dict[str, tuple[str, int, int]]:
    """Item code -> (HD category folder, inventory width, height)."""
    out = {}
    for table, category in BASE_TABLES.items():
        for r in rows(table):
            if r.get("code") and r.get("invwidth"):
                out[r["code"]] = (category, int(r["invwidth"]), int(r["invheight"]))
    return out


def base_assets() -> dict[str, str]:
    """Item code -> its asset in items.json, such as helmet/avenger_guard."""
    entries = json.loads((UNITS_HD / "items.json").read_text(encoding="utf-8-sig"))
    return {code: v["asset"] for e in entries for code, v in e.items() if "asset" in v}


def unique_codes() -> dict[str, set[str]]:
    """uniques.json key -> base item codes, keyed the way the art's file names are (letters and digits only).

    A name can have several uniqueitems rows (Crackleshot: a spawnable 6hb row and an unspawnable 6sb one). The
    spawnable rows count when there are any, so the icon follows the item that drops; plan() refuses a name whose
    counted rows still disagree on the base."""
    named: dict[str, list[dict[str, str]]] = {}
    for r in rows("uniqueitems.txt"):
        if r.get("index"):
            named.setdefault(re.sub(r"[^a-z0-9]", "", r["index"].lower()), []).append(r)
    out = {}
    for name, found in named.items():
        counted = [r for r in found if r.get("spawnable") == "1"] or found
        out[name] = {r["code"] for r in counted}
    return out


def fit(img: Image.Image, width: int, height: int) -> Image.Image:
    img = img.convert("RGBA")
    if img.size == (width, height):
        return img
    s = min(width / img.width, height / img.height)
    img = img.resize((max(1, round(img.width * s)), max(1, round(img.height * s))), Image.LANCZOS)
    canvas = Image.new("RGBA", (width, height))
    canvas.paste(img, ((width - img.width) // 2, (height - img.height) // 2))
    return canvas


def entry_pattern(key: str) -> re.Pattern:
    return re.compile(r'("' + re.escape(key) + r'": \{\s*"normal": ")([^"]*)(")')


def plan() -> list[dict]:
    """One dict per PNG: key, png, category, folder, size, sprite path, asset value, unit files. Fails on any mismatch."""
    text = UNIQUES_JSON.read_text(encoding="utf-8-sig")
    codes, base, assets = unique_codes(), bases(), base_assets()
    out, errors = [], []
    for png in sorted(ART.glob("*.png")):
        key = key_of(png)
        m = entry_pattern(key).search(text)
        found = codes.get(key.replace("_", ""), set())
        if not m:
            errors.append(f"{png.name}: no uniques.json entry {key!r}")
            continue
        if len(found) != 1 or next(iter(found)) not in base:
            errors.append(f"{png.name}: needs one base item, uniqueitems.txt gives {sorted(found)}")
            continue
        code = next(iter(found))
        category, cw, ch = base[code]
        folder = m.group(2).rsplit("/", 1)[0]
        asset = f"{folder}/unique_{key}"
        out.append({"key": key, "png": png, "category": category, "size": (cw * FOOTPRINT, ch * FOOTPRINT),
                    "asset": asset, "sprite": ITEMS_HD / category / f"{asset}.sprite",
                    "base_unit": f"hd/items/{category}/{assets[code]}.json",
                    "unit": UNITS_HD / category / f"{asset}.json"})
    if errors:
        raise SystemExit("\n".join(errors))
    return out


def repoint(text: str, key: str, asset: str) -> str:
    start = re.search(r'"' + re.escape(key) + r'": \{', text)
    end = text.index("}", start.end())
    block = re.sub(r'("(?:normal|uber|ultra)": ")[^"]*(")', lambda m: m.group(1) + asset + m.group(2),
                   text[start.end():end])
    return text[:start.end()] + block + text[end:]


def main() -> None:
    ap = argparse.ArgumentParser(description="Build the uniques' HD inventory icons.")
    ap.add_argument("--game", type=Path, required=True, help="D2R install folder, read only")
    game = ap.parse_args().game
    import pd2_art
    images = pd2_art.modkit()[2]
    from modkit import casc
    store = casc.Storage(game)
    raw = UNIQUES_JSON.read_bytes()
    bom = raw.startswith(b"\xef\xbb\xbf")
    text = raw.decode("utf-8-sig")
    for item in plan():
        img = fit(Image.open(item["png"]), *item["size"])
        images.write_sprite(item["sprite"], (img.width, img.height, img.tobytes()))
        item["unit"].parent.mkdir(parents=True, exist_ok=True)
        item["unit"].write_bytes(store.read(f"data:data/{item['base_unit']}"))
        text = repoint(text, item["key"], item["asset"])
        print(f"{item['key']}: {item['size'][0]}x{item['size'][1]} -> {item['category']}/{item['asset']}")
    store.close()
    UNIQUES_JSON.write_bytes((b"\xef\xbb\xbf" if bom else b"") + text.encode("utf-8"))


if __name__ == "__main__":
    main()

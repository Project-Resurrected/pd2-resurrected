"""Map immunities (#3122): each map item's tooltip names the immunities its monsters have, like "Immunities: C120, F120".

    py -3 tools/map_immunities.py            rewrite the committed map rows and strings
    py -3 tools/map_immunities.py --check    exit 1 when they are out of date (the test runs this)

A map item (misc m01-m40) opens the level in its `len`, plus that level's other levels (native_area.h MultiLevels).
Each level's monsters are:
- its Hell pool, levels.txt nmon1-25, when NumMon spawns any;
- its bosses: native_area.h's placeholder swaps, the Outer Void's three boss lists (common/boss_sets.h), and a `*Boss`
  its DS1s place by name (Demon Road has no swap).
A damage type shows when the highest base Hell resist among them is 100 or more. Map affixes, random unique mods, map
events and added groups are rolled per map, so they never count. The line is static text: the map's spelldescstr is its
own MapTier<code> (the tier line, then the immunities), in strings/, strings-legacy/ and merge/strings.json.
"""
from __future__ import annotations

import csv
import json
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DATA = ROOT / "files/data"
EXCEL = DATA / "global/excel"
MAPS = ROOT / "plugin/core-events/maps"
# letter, monstats column, D2R colour (blue, red, yellow, green, purple, tan); \xff is the colour byte
ELEMENTS = (("C", "ResCo(H)", "3"), ("F", "ResFi(H)", "1"), ("L", "ResLi(H)", "9"), ("P", "ResPo(H)", "2"),
            ("M", "ResMa(H)", ";"), ("Ph", "ResDm(H)", "7"))
MINIMUM = 100
OUTER_VOID = 201
STRING_FILES = [DATA / f"local/lng/{d}/item-modifiers.json" for d in ("strings", "strings-legacy")]


def _rows(path: Path) -> list[dict[str, str]]:
    with path.open(encoding="latin-1", newline="") as f:
        return list(csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE))


def ds1_objects(path: Path) -> tuple[int, list[tuple[int, int]]]:
    """A version 18 DS1's header act (0-based) and its objects' (type, id): 1 a monster, 2 an object."""
    data = path.read_bytes()
    ver, w, h, act, tag, files = struct.unpack_from("<6i", data)
    if ver != 18:
        raise ValueError(f"{path.name}: DS1 version {ver}")
    pos = 24
    for _ in range(files):
        pos = data.index(b"\0", pos) + 1
    walls, floors = struct.unpack_from("<2i", data, pos)
    pos += 8 + (walls * 2 + floors + 1 + (tag in (1, 2))) * (w + 1) * (h + 1) * 4
    return act, [struct.unpack_from("<2i", data, pos + 4 + i * 20) for i in range(struct.unpack_from("<i", data, pos)[0])]


def ds1_monsters(path: Path) -> list[int]:
    """The monpreset ids of a version 18 DS1's monster objects."""
    return [oid for kind, oid in ds1_objects(path)[1] if kind == 1]


def pools() -> dict[str, tuple[int, set[str]]]:
    """Map item code -> (its entry level, the monstats Ids of every level it opens)."""
    monstats = [r["Id"] for r in _rows(EXCEL / "monstats.txt") if r["Id"] != "Expansion"]  # row ids skip the divider
    levels = {int(r["Id"]): r for r in _rows(EXCEL / "levels.txt") if r["Id"].isdigit()}
    prests = _rows(EXCEL / "lvlprest.txt")
    places: dict[int, list[str]] = {}
    for r in _rows(EXCEL / "monpreset.txt"):
        places.setdefault(int(r["Act"] or 0), []).append(r["Place"])

    area = (MAPS / "native_area.h").read_text("utf-8")
    imperial = re.search(r"ImperialBossRoom = (\d+);", area).group(1)
    bosses: dict[int, set[str]] = {}
    for level, row in re.findall(r"\{(\d+|ImperialBossRoom), Placeholder\w+, (\d+)\}", area):  # not the Drop row
        bosses.setdefault(int(imperial if level == "ImperialBossRoom" else level), set()).add(monstats[int(row)])
    multi = {int(entry): [int(n) for n in more.split(",")]
             for entry, more in re.findall(r"\{(\d+), \{([\d, ]+)\}\}", area)}
    sets = (MAPS.parents[1] / "common/boss_sets.h").read_text("utf-8")
    for ids in re.findall(r"MaterialBosses[ABC]\[\] = \{([\d, ]+)\};", sets):
        bosses.setdefault(OUTER_VOID, set()).update(monstats[int(n)] for n in ids.split(","))

    def level_monsters(level: int) -> set[str]:
        row = levels[level]
        found = set(bosses.get(level, ()))
        if int(row["NumMon"] or 0):
            found |= {row[f"nmon{i}"] for i in range(1, 26) if row.get(f"nmon{i}")}
        act = places[int(row["Act"]) + 1]
        for prest in prests:
            if prest["LevelId"] != str(level):
                continue
            for name in (prest[f"File{i}"] for i in range(1, 7)):
                if name not in ("", "0"):
                    found |= {act[i] for i in ds1_monsters(DATA / "global/tiles" / name.lower())
                              if 0 <= i < len(act) and act[i].endswith("Boss") and act[i] in monstats}
        return found

    out = {}
    for item in _rows(EXCEL / "misc.txt"):
        if re.fullmatch(r"m\d\d", item["code"]):
            entry = int(item["len"])
            out[item["code"]] = (entry, set().union(*map(level_monsters, [entry, *multi.get(entry, [])])))
    return out


def line(monsters: set[str], monstats: dict[str, dict[str, str]]) -> str:
    """The "Immunities: ..." text for some monsters, "" when no damage type reaches MINIMUM."""
    parts = []
    for letter, column, color in ELEMENTS:
        top = max(int(monstats[m][column] or 0) for m in monsters)
        if top >= MINIMUM:
            parts.append(f"\xffc{color}{letter}{top}\xffc0")
    return "Immunities: " + ", ".join(parts) if parts else ""


def expected() -> dict[str, str]:
    """Map item code -> its tooltip text."""
    monstats = {r["Id"]: r for r in _rows(EXCEL / "monstats.txt")}
    types = {r["code"]: r["type"] for r in _rows(EXCEL / "misc.txt")}
    shared = {e["Key"]: e["enUS"] for e in json.loads(STRING_FILES[0].read_bytes().decode("utf-8-sig"))}
    out = {}
    for code, (_entry, monsters) in pools().items():
        # t1m-t3m tiers, t4m group dungeons, t5m unique maps (which show tier 3)
        tier = int(types[code][1])
        head = shared["DungeonTier"] + "\xffc0" if tier == 4 else shared[f"MapTier{min(tier, 3)}"]
        text = line(monsters, monstats)
        out[code] = f"{head}\n{text}" if text else head
    return out


def build() -> dict[Path, bytes]:
    """Every file this changes, as its new bytes."""
    texts = {f"MapTier{code}": text for code, text in expected().items()}
    files: dict[Path, bytes] = {}

    path = EXCEL / "misc.txt"
    lines = path.read_bytes().decode("latin-1").split("\n")
    head = lines[0].rstrip("\r").split("\t")
    code_at, str_at = head.index("code"), head.index("spelldescstr")
    for i, ln in enumerate(lines[1:], 1):
        cells = ln.rstrip("\r").split("\t")
        if len(cells) > code_at and f"MapTier{cells[code_at]}" in texts:
            cells[str_at] = f"MapTier{cells[code_at]}"
            lines[i] = "\t".join(cells) + ("\r" if ln.endswith("\r") else "")
    files[path] = "\n".join(lines).encode("latin-1")

    path = ROOT / "merge/strings.json"
    raw = path.read_bytes().decode("utf-8")
    nl = "\r\n" if "\r\n" in raw else "\n"
    strings = json.loads(raw)
    # a held key keeps its ID; a new one takes the next above every strings file's
    ids = {k: v[0] for k, v in strings["ids"].items()}
    nxt = 1 + max(*ids.values(), *(e["id"] for p in STRING_FILES[0].parent.glob("*.json")
                                   for e in json.loads(p.read_bytes().decode("utf-8-sig"))))
    new = [k for k in texts if k not in ids]
    ids.update({k: nxt + i for i, k in enumerate(new)})
    # text surgery, not a re-dump: the file keeps its own layout and line order
    out_lines = raw.split(nl)
    for block, fmt in (("texts", lambda k: json.dumps(texts[k], ensure_ascii=False)),
                       ("ids", lambda k: f'[{ids[k]}, "item-modifiers.json"]')):
        start = out_lines.index(f'  "{block}": {{')
        end = next(i for i in range(start, len(out_lines)) if out_lines[i] in ("  }", "  },"))
        missing = dict.fromkeys(texts)
        for i in range(start + 1, end):
            key = out_lines[i].split('"')[1]
            if key in texts:
                comma = "," if out_lines[i].endswith(",") else ""
                out_lines[i] = f"    {json.dumps(key)}: {fmt(key)}{comma}"
                del missing[key]
        if missing:
            out_lines[end - 1] += ","
            add = [f"    {json.dumps(k)}: {fmt(k)}," for k in missing]
            add[-1] = add[-1][:-1]
            out_lines[end:end] = add
    files[path] = nl.join(out_lines).encode("utf-8")

    for path in STRING_FILES:
        old = path.read_bytes().decode("utf-8-sig")
        entries = json.loads(old)
        held = {e["Key"]: e for e in entries}
        template = held["MapTier1"]
        for key, text in texts.items():
            if key not in held:
                held[key] = {"id": ids[key], "Key": key}
                entries.append(held[key])
            held[key].update({lang: text for lang in template if lang not in ("id", "Key")})
        out = json.dumps(entries, indent=2, ensure_ascii=False).replace("\n", "\r\n")
        files[path] = b"\xef\xbb\xbf" + out.encode("utf-8")
    return files


def main() -> int:
    files = build()
    stale = [p for p, b in files.items() if p.read_bytes() != b]
    if "--check" in sys.argv:
        for p in stale:
            print("out of date:", p.relative_to(ROOT))
        return 1 if stale else 0
    for p in stale:
        p.write_bytes(files[p])
        print("wrote", p.relative_to(ROOT))
    return 0


if __name__ == "__main__":
    sys.exit(main())

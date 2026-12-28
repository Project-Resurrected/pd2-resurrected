"""HD looks of the missiles PD2 adds: every appended missiles.txt row gets a data/hd/missiles/missiles.json entry, or
D2R's HD renderer draws nothing for it (the missile still works). Stand-in art (pd2-asset-inventory.md, Missile DCC).

A new missile takes the model of the D2R missile with the same `CelFile` (the classic art; the model most D2R rows
with it use). merge/missiles-hd.tsv has one line per missile whose `CelFile` no D2R row has (PD2's own art):
`missile <tab> like`, the D2R missile whose model it takes. A new missile with neither fails the merge, so none is
skipped silently; so does a line for a missile that is not new or has a `CelFile` match, so the list never goes stale.
"""
from __future__ import annotations

import json
import re
from collections import Counter
from pathlib import Path

from pd2_table import Table, excel

HD = Path("hd") / "missiles" / "missiles.json"


class MissileHdError(ValueError):
    pass


def hd_key(name: str) -> str:
    """The key D2R looks a missile name up by in missiles.json (its converter: 3.4 0x6669f0, called at 0x6640e4): lower
    case, with a _ before a capital that follows a letter or digit and before a digit that follows a letter. An
    apostrophe is dropped, any other sign is a _: bighead1 -> bighead_1, teethRathma -> teeth_rathma."""
    words = re.sub(r"(?<=[A-Za-z0-9])(?=[A-Z])|(?<=[A-Za-z])(?=[0-9])", "_", name.rstrip(" )"))
    return re.sub(r"[^a-z0-9]", "_", words.lower().replace("'", ""))


def cel(row: list[str], col: int) -> str:
    return row[col].lower().rsplit("\\", 1)[-1]  # PD2 and D2R differ on the expansion\ folder prefix


def entries(mod: Table, d2r: Table, models: dict, likes: dict[str, str]) -> dict[str, str]:
    """missiles.json key -> model for every mod row not in D2R's table. likes: missile (lower case) -> D2R missile."""
    c, dc = mod.header.index("CelFile"), d2r.header.index("CelFile")
    by_cel: dict[str, Counter] = {}
    for r in d2r.rows:
        if r[0] and hd_key(r[0]) in models:
            by_cel.setdefault(cel(r, dc), Counter())[models[hd_key(r[0])]] += 1
    vanilla = {r[0].lower() for r in d2r.rows}
    out, missing, stale = {}, [], set(likes)
    for r in mod.rows:
        name = r[0]
        if not name or name.lower() in vanilla:
            continue
        key, like = hd_key(name), likes.get(name.lower())
        stale.discard(name.lower())
        if key in models or key in out:
            raise MissileHdError(f"'{name}': missiles.json already has '{key}'")
        if like is not None:
            if cel(r, c) in by_cel:
                raise MissileHdError(f"'{name}' has a CelFile match ({by_cel[cel(r, c)].most_common(1)[0][0]}): "
                                     "delete its line")
            if hd_key(like) not in models:
                raise MissileHdError(f"'{name}': '{like}' has no missiles.json entry")
            out[key] = models[hd_key(like)]
        elif cel(r, c) in by_cel:
            out[key] = by_cel[cel(r, c)].most_common(1)[0][0]
        else:
            missing.append(f"{name} ({r[c] or 'no CelFile'})")
    if missing:
        raise MissileHdError(f"no HD model for {len(missing)} new missiles, add lines: {', '.join(missing)}")
    if stale:
        raise MissileHdError(f"lines for missiles that are not new: {', '.join(sorted(stale))}")
    return out


def read_lines(path: Path) -> dict[str, str]:
    likes = {}
    for n, line in enumerate(path.read_text("utf-8").splitlines(), 1):
        if line and not line.startswith("#"):
            parts = line.split("\t")
            if len(parts) != 2 or not all(parts):
                raise MissileHdError(f"line {n}: want 'missile<tab>like'")
            likes[parts[0].lower()] = parts[1]
    return likes


def apply(rule: Path, pd2_data: Path, d2r_data: Path, out_data: Path) -> None:
    """pd2_merge rule kind for merge/missiles-hd.tsv: write missiles.json for the missiles.txt the id rule wrote."""
    models = json.loads((d2r_data / HD).read_text("utf-8-sig"))
    new = entries(Table(excel(out_data) / "missiles.txt"), Table(excel(d2r_data) / "missiles.txt"), models,
                  read_lines(rule))
    (out_data / HD).parent.mkdir(parents=True, exist_ok=True)
    (out_data / HD).write_text(json.dumps(models | new, separators=(",", ":")), "utf-8")
    sprites = classic_sprites(Table(excel(out_data) / "missiles.txt"), pd2_data, out_data)
    print(f"  missiles-hd: {len(new)} entries for new missiles, {sprites} PD2 classic sprites")


def classic_sprites(mod: Table, pd2_data: Path, out_data: Path) -> int:
    """Copy PD2's DCC for every row whose CelFile pd2-data has: D2R ships none of PD2's missile art, so legacy mode drew
    nothing for these missiles (Holy Nova, #350). Returns the count."""
    c, src, dst = mod.header.index("CelFile"), pd2_data / "global" / "missiles", out_data / "global" / "missiles"
    names = sorted({f"{cel(r, c)}.dcc" for r in mod.rows if r[c] and (src / f"{cel(r, c)}.dcc").is_file()})
    dst.mkdir(parents=True, exist_ok=True)
    for n in names:
        (dst / n).write_bytes((src / n).read_bytes())
    return len(names)

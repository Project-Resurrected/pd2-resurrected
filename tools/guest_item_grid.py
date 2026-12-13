"""Compile the mod's item footprints for the UI thread, where SDK tables are unavailable."""
import csv
from pathlib import Path
import sys

EXCEL = Path(__file__).resolve().parents[1] / "files/data/global/excel"
ACCESSORIES = {"ring", "amul", "jewl", "cjwl", "scha", "mcha", "lcha", "csch", "schp", "mchp", "lchp"}


def bases():
    seen = set()
    for table in ("armor", "weapons", "misc"):
        with (EXCEL / f"{table}.txt").open(encoding="latin1", newline="") as stream:
            for row in csv.DictReader(stream, delimiter="\t", quoting=csv.QUOTE_NONE):
                code = row["code"]
                if not code:
                    continue
                if not code.isascii() or not code.isalnum() or len(code) > 4 or code in seen:
                    raise ValueError(f"Invalid or duplicate base {code!r}")
                seen.add(code)
                ordinary = (table != "misc" or row["type"] in ACCESSORIES) and all(
                    row.get(field, "") in ("", "0")
                    for field in ("stackable", "quest", "AdvancedStashStackable")
                )
                yield code, int(row["invwidth"]), int(row["invheight"]), ordinary


if __name__ == "__main__":
    for code, w, h, ordinary in bases():
        print(f'case pd2::affinity::Code("{code}"): return {{{w}, {h}, {str(ordinary).lower()}}};')

"""Compile the mod's item footprints for the UI thread, where SDK tables are unavailable."""
import csv
from pathlib import Path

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
                stack = row.get("stackable", "") not in ("", "0")
                # Stock-tab stackables and quest items stay out; plain stacks (runes r01s, keys, throwing weapons) may move whole
                ordinary = (table != "misc" or row["type"] in ACCESSORIES or stack) and all(
                    row.get(field, "") in ("", "0") for field in ("quest", "AdvancedStashStackable")
                )
                yield code, int(row["invwidth"]), int(row["invheight"]), ordinary, stack


if __name__ == "__main__":
    for code, w, h, ordinary, stack in bases():
        print(f'case pd2::affinity::Code("{code}"): return {{{w}, {h}, {str(ordinary).lower()}, {str(stack).lower()}}};')

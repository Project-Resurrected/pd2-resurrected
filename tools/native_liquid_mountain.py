"""Descent, Daken-Shar and Hidden Waterways river channels (#3660)."""
from pathlib import Path

DESCENT = ("descend", "descend_2", "descend_3", "descend_4")
MAPS = (*DESCENT, "dakenshar", "zharrivers")
SOURCES = ("native_shore.py", "native_riverbed.py", "native_water.py")
RIVER = tuple((2, n) for n in range(20, 25))
ARREAT = ((40, 0), (40, 1))


def kind(name, key):
    style, n = key
    if style in (20, 21):  # a5_rotatedriver, including the Descent copy
        return "bank"
    if name in DESCENT:
        if key in RIVER:
            return "fill"
        if style in (2, 3):
            return "bank"
        if style == 30 and n in (6, 10, 14, 15, 16, 18, 19, 21, 22, 27, 29, 30, 33, 34, 35, 37, 38, 39):
            return "bank"  # only mixed bridge faces, never the plank decks
        if style == 16 and 1 <= n <= 14:
            return "pond"
    elif style in (40, 41):
        # These two fills are blocked by DS1 NO_WALK, not the custom DT1 flags.
        return "fill" if key in ARREAT else "bank"
    return None


def layout(name, mod, export):
    import native_riverbed
    anchors = RIVER if name in DESCENT else ARREAT
    return native_riverbed.layout(name, mod, export, kind, anchors)


def paint(name, key, tile):
    import native_riverbed
    return native_riverbed.paint(kind(name, key[1:3]), tile)


def fits(m, mod, export):
    layout(m, mod, export)
    return True


def build(context):
    out = context.out / "water"
    context.run(Path(__file__).name, "--out", out)
    return [out]


def generate(name, mod, export, out):
    import native_shore
    native_shore.emit(name, mod, export, out, layout, paint, namespace="mountain", ease=1.0)


if __name__ == "__main__":
    import native_shore
    native_shore.main(MAPS, generate)

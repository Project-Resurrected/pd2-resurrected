"""Blood Moon and Skovos Stronghold river beds, crossings and pools (#3659)."""
from pathlib import Path

MAPS = ("tristmap", "tristmapv2", "tristmapv3", "skovosstrongholdv1", "skovosstrongholdv2")
SOURCES = ("native_shore.py", "native_riverbed.py", "native_water.py")
ENTITY_LIMITS = {"tristmap": 6200}  # 6,193 painted entities and seven river blocks
FILLS = tuple((2, n) for n in range(20, 25))
# Mixed bridge faces only. 4.0 in Blood Moon is scorched town ground, also grey.
BRIDGE = {4, 6, 7, 8, 10, 11, 12, 14, 15, 16, 18, 19, 21, 22, 27, 29, 30, 31, 33, 34, 35, 37, 38, 39}


def kind(name, key):
    style, n = key
    if key in FILLS:
        return "fill"
    if style in (2, 3) or (style == 4 and n in BRIDGE):
        return "bank"
    if name.startswith("skovos"):
        if style == 21:
            return "bank"
        if (style == 16 and 1 <= n <= 14) or (style == 17 and 8 <= n <= 13):
            return "pond"
    return None


def layout(name, mod, export):
    import native_riverbed
    return native_riverbed.layout(name, mod, export, kind, FILLS)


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
    native_shore.emit(name, mod, export, out, layout, paint, namespace="stony", ease=1.0)


if __name__ == "__main__":
    import native_shore
    native_shore.main(MAPS, generate)

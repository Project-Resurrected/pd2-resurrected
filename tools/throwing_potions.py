"""Build the blue cold and yellow lightning throwing potions from D2R's own gas potions.

Each size keeps the gas potion's meshes, normal and ORM maps; only the liquid's colour in the albedo changes. Writes the
textures, models, item units, missile units and flight effects under files/data/hd, their two index records, and the
potion rows of missiles.json. Safe to run again (#4044).

    py -3 tools/throwing_potions.py --toolkit <d2rAI-toolkit> --game <D2R folder>   (MODKIT_CASCLIB = CascLib.dll)
"""
import argparse
import base64
import json
import struct
import sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / "files"
POTIONS = "data/hd/items/weapon/potion"
# size: (gas potion, its albedo, its missile, size letter)
SIZES = {
    "small": ("strangling_gas_potion", "weapon_strangling_gas_potion_ALB", "mslgpl", "s"),
    "medium": ("choking_gas_potion", "choking_gas_potion_ALB", "mslgpm", "m"),
    "large": ("rancid_gas_potion", "weapon_rancid_gas_potion_ALB", "mslgps", "l"),
}
# kind: (code letter, missile name part, hue in degrees, saturation cap, value gain, value gamma)
KINDS = {"cold": ("c", "cold", 213, .92, 1.15, .80), "lightning": ("l", "light", 48, .95, 1.30, .72)}
# D2R's gas missiles count from large to small, the mod's tiers from small to large.
GAS = {"tpot_gas_small": "mslgpl", "tpot_gas_medium": "mslgpm", "tpot_gas_large": "mslgps"}


def smooth(x, a, b):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def recolor(rgba, hue, sat_cap, gain, gamma):
    """Turn the green liquid to `hue`; cork, rope, seal and clear glass are outside the mask."""
    f = rgba[..., :3].astype(float) / 255
    top, low = f.max(-1), f.min(-1)
    d = top - low + 1e-9
    r, g, b = f[..., 0], f[..., 1], f[..., 2]
    h = np.where(top == r, ((g - b) / d) % 6, np.where(top == g, (b - r) / d + 2, (r - g) / d + 4)) * 60
    s = np.where(top > 0, d / np.maximum(top, 1e-6), 0)
    mask = smooth(h, 58, 74) * (1 - smooth(h, 165, 185)) * smooth(s, .10, .25) * smooth(d, .02, .06)
    v, s = np.clip(top ** gamma * gain, 0, 1), np.minimum(s, sat_cap)
    i, fr = divmod(hue / 60, 1)
    p, q, t = v * (1 - s), v * (1 - s * fr), v * (1 - s * (1 - fr))
    new = np.stack([(v, t, p), (q, v, p), (p, v, t), (p, q, v), (t, p, v), (v, p, q)][int(i)], -1)
    out = rgba.copy()
    m = mask[..., None]
    out[..., :3] = np.clip((f * (1 - m) + new * m) * 255 + .5, 0, 255)
    return out


def thumbnail(levels, first):
    """The cache's copy of the smallest mips: {u32 count, u32 4}, then per mip {size, self-relative offset}, then the data."""
    part = levels[first:]
    head, at = struct.pack("<II", len(part), 4), 0
    for k, lv in enumerate(part):
        head += struct.pack("<II", len(lv), 8 * (len(part) - k) - 4 + at)
        at += len(lv)
    return base64.b64encode(head + b"".join(part)).decode()


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--toolkit", required=True)
    ap.add_argument("--game", required=True)
    a = ap.parse_args()
    sys.path.insert(0, a.toolkit)
    from assetkit.formats import d2r_mesh, d2r_texture, hd_particles, model_lod_desc
    from modkit import casc
    game = casc.Storage(a.game)

    def read(name):
        return game.read("data:" + name)

    def put(name, data):
        path = DATA / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)

    cache_path, lod_path = DATA / "data/hd/texture_desc_cache.json", DATA / "data/hd/model_lod_desc.bin"
    rows = json.loads(cache_path.read_bytes())
    by_name = {r["filename"].lower(): r for r in rows}
    table = lod_path.read_bytes()
    new_rows, own, names = [], {}, dict(GAS)
    for kind, (letter, part, *colour) in KINDS.items():
        for size, (gas, albedo, missile, s) in SIZES.items():
            name = f"{kind}_potion_{size}"
            gas_model, model = f"{POTIONS}/{gas}/{gas}.model", f"{POTIONS}/{name}/{name}.model"
            gas_alb, alb = f"{POTIONS}/{gas}/{albedo}.texture", f"{POTIONS}/{name}/{name}_alb.texture"
            # texture and its index row
            fmt, w, h, levels = d2r_texture.parse_texture(read(gas_alb))[:4]
            pixels = recolor(d2r_texture.decode(fmt, w, h, levels[0]), *colour)
            d2r_texture.write_bc3(DATA / alb, pixels, len(levels))
            row = dict(by_name[gas_alb.lower()], filename=alb)
            written = d2r_texture.read_texture(DATA / alb)[3]
            row["thumbnailBase64"] = thumbnail(written, row["thumbnailMip"])
            new_rows.append(row)
            # models and their index records
            for k in range(5):
                tmp = DATA / f"{POTIONS}/{name}/{name}_lod{k}.model"
                put(tmp.relative_to(DATA), read(f"{POTIONS}/{gas}/{gas}_lod{k}.model"))
                gr2, tree = d2r_mesh.load_model(tmp)
                for me in tree["Meshes"]:
                    d2r_mesh.set_albedo(tree, me["Name"], alb)
                d2r_mesh.write_model(gr2, tree, tmp)
            own[model] = model_lod_desc.records(table, gas_model)
            # item unit (held and dropped), named after its inventory picture
            put(f"data/hd/items/weapon/pd2/inv{letter}p{s}.json",
                _swap(read(f"{POTIONS}/{gas}.json"), {gas_model: model, gas_alb: alb}))
            # missile unit and its effect
            fx, new_fx = (f"data/hd/vfx/particles/missiles/{m}/vfx_{m}.particles" for m in (missile, f"msl{letter}p{s}"))
            put(f"data/hd/missiles/msl{letter}p{s}.json",
                _swap(read(f"data/hd/missiles/{missile}.json"), {gas_model: model, fx: new_fx, f'"{missile}"': f'"msl{letter}p{s}"'}))
            put(new_fx, hd_particles.apply(read(fx), {"textures": {gas_model: model}}))
            names[f"tpot_{part}_{size}"] = f"msl{letter}p{s}"

    added = {r["filename"].lower() for r in new_rows}
    raw = cache_path.read_bytes()
    if added & by_name.keys():
        rows = [r for r in rows if r["filename"].lower() not in added]
        raw = json.dumps(rows, separators=(",", ":")).encode()
    cache_path.write_bytes(raw[:-1] + b"," + json.dumps(new_rows, separators=(",", ":")).encode()[1:])
    lod_path.write_bytes(model_lod_desc.compact(model_lod_desc.add_own(table, own)))

    path = DATA / "data/hd/missiles/missiles.json"
    raw = path.read_bytes()
    for key, unit in names.items():
        old = json.loads(raw)[key]
        raw = _swap(raw, {f'"{key}":"{old}"': f'"{key}":"{unit}"'})
    path.write_bytes(raw)
    print(len(own), "models,", len(new_rows), "textures,", len(names), "missiles")


def _swap(raw, pairs):
    for old, new in pairs.items():
        if old.encode() not in raw:
            raise ValueError(f"{old} not found")
        raw = raw.replace(old.encode(), new.encode())
    return raw


if __name__ == "__main__":
    main()

"""Build one native water fragment from a map's shorelines. No map discovery or tile selection here."""
import json
import re
from pathlib import Path

import numpy as np

import native_lava as liquid

RIVER = "data/hd/env/model/act3/jungle/act3_jungle_water_flow/rive.model"
PRESET = "hd/env/preset/act3/jungle/rive.json"
SIDE = liquid.SPAN * liquid.T
ICE_MODEL = "data/hd/env/model/expansion/icecave/expansion_icecave_water_flow/"
ICE_BIOME = {"riverice01", "riverice02", "riverice03", "riverice04", "poolroom02"}
ICE_EMPTY = {"riverice05", "poolroom01", "poolroom03"}


def _ice_textures(tree, mat, name):
    """Stock Ice Cave exports keep the real texture objects only in the material."""
    constants = mat["ExtendedData"].obj
    if (mat.get("Name") != f"{name}_water" or constants.get("technique") != "WaterMaterial"
            or constants.get("UseFlowTexture") != 1):
        raise ValueError("expected an Ice Cave water material with flow")
    top = tree["Textures"]
    if name in ICE_BIOME:
        if len(top) != 1 or Path(top[0].get("FromFileName") or "").name != "expansion_icecave.biome":
            raise ValueError("expected only the Ice Cave biome placeholder")
    elif top:
        raise ValueError("expected an empty Ice Cave texture list")

    expected = (
        ("NormalTexture", "data/hd/env/texture/global/water/water_ocean01_NRM.texture"),
        ("DetailNormalTexture", "data/hd/env/texture/global/water/water_ocean02_NRM.texture"),
        ("FoamMaskTexture", "data/hd/env/texture/global/water/foam_ocean01_MSK.texture"),
        ("WaterFlowTexture", f"data/hd/env/texture/global/flow/expansion/icecave/{name}_FLOW.texture"),
    )
    textures = []
    for entry, (usage, path) in zip(mat["Maps"], expected, strict=True):
        source = entry.get("Map")
        texture = source.get("Texture") if source else None
        if entry.get("Usage") != usage or not texture or texture.get("FromFileName") != path:
            raise ValueError(f"expected Ice Cave {usage} map {path}")
        textures.append(texture)
    return textures


def _material(tree, texture, flow_suffix, transmission, foam, direction, *, model=RIVER,
              shallow_rgba=None, normal_intensity=None):
    mat, = tree["Materials"]
    constants = mat["ExtendedData"].obj
    name = Path(model).stem.lower()
    ice = None
    if model.lower() == f"{ICE_MODEL}{name}.model" and name in ICE_BIOME | ICE_EMPTY:
        ice = _ice_textures(tree, mat, name)
    settings = {"WaterTransmissionDistanceMax": transmission, "ShoreFoamDepth": foam}
    if shallow_rgba is not None:
        rgba = np.asarray(shallow_rgba, dtype=float)
        if rgba.shape != (4,) or not ((0 <= rgba) & (rgba <= 1)).all():
            raise ValueError("expected four shallow RGBA values in [0, 1]")
        if np.shape(constants.get("ShallowAlbedo")) != (3,):
            raise ValueError("water donor lacks RGB ShallowAlbedo")
        constants["ShallowAlbedo"] = rgba[:3].astype(np.float32).tolist()
        settings["ShallowAlpha"] = rgba[3]
    if normal_intensity is not None:
        intensity = np.asarray(normal_intensity)
        if (intensity.ndim or intensity.dtype.kind not in "iuf"
                or not 0 <= normal_intensity <= float(np.finfo(np.float32).max)):
            raise ValueError("expected a nonnegative finite normal intensity")
        settings["WaterFlowNormalIntensity"] = normal_intensity
    if flow_suffix is None:
        if constants.get("UseFlowTexture") != 0:
            raise ValueError("constant current requires UseFlowTexture=0")
    else:
        if liquid.rename(tree, flow_suffix.lower(), texture) != 1:
            raise ValueError(f"expected one water flow map ending in {flow_suffix}")
        settings["WaterFlowDirection"] = direction  # flow_pixels encodes a quarter turn
    for key, value in settings.items():
        if constants.get(key) is None:
            raise ValueError(f"water donor lacks {key}")
        constants[key] = float(np.float32(value))
    paths = [m["Map"]["Texture"]["FromFileName"] for m in mat["Maps"]]
    if flow_suffix is not None and texture not in paths:
        raise ValueError("flow map missing from water material")
    if ice is not None:
        if paths[-1] != texture:
            raise ValueError("expected a private Ice Cave flow map")
        tree["Textures"] = ice
    else:
        for t, path in zip(tree["Textures"], paths, strict=True):  # replace exporter's .tga placeholders
            t["FromFileName"] = path
    return paths


def _parts(points, tris):
    """Keep the longest prefix of whole triangles that fits, in source order."""
    limit = 65535
    if len(points) <= limit:
        yield points, tris
        return

    def remap(batch):
        used, indices = np.unique(batch, return_inverse=True)
        return points[used], indices.reshape(-1, 3)

    start, seen = 0, set()
    for i, tri in enumerate(tris):
        seen.update(tri)
        if len(seen) > limit:
            yield remap(tris[start:i])
            start, seen = i, set(tri)
    yield remap(tris[start:])


def _sheets(mesh, origin, pieces):
    """Refill the donor in place. Save each sheet before advancing to the next."""
    triangles = np.concatenate(pieces).astype(float, copy=False)
    if triangles.shape[1:] != (3, 2) or not len(triangles):
        raise ValueError("expected nonempty (n, 3, 2) water triangles")
    local = triangles - origin
    if not ((local >= 0) & (local <= liquid.BLOCK)).all():
        raise ValueError(f"water outside block at {origin}")
    a, b, c = triangles.transpose(1, 2, 0)
    if ((b[0] - a[0]) * (c[1] - a[1]) >= (b[1] - a[1]) * (c[0] - a[0])).any():
        raise ValueError("water triangles must face up")
    points, at = np.unique(triangles.reshape(-1, 2), axis=0, return_inverse=True)
    # All parts need the unsplit block's scale so shared edges round to identical shorts.
    position_max = local.max() * liquid.CELL
    for part, tris in _parts(points, at.reshape(-1, 3)):
        x, z = ((part - origin) * liquid.CELL).T
        liquid.fill(mesh, np.stack([x, np.zeros_like(x), z], 1), part / liquid.SPAN, tris, position_max=position_max)
        _packed_bounds(mesh)
        yield mesh


def _packed_bounds(mesh):
    # fill rounds x and z up to signed shorts. Bound the positions the shader actually sees.
    ext = mesh["ExtendedData"].obj
    pos = np.array([v["Position"][:3] for v in mesh["PrimaryVertexData"]["Vertices"].obj])
    for end, bound in (("Min", np.min), ("Max", np.max)):
        coords = np.float32(bound(pos, axis=0) * ext["VertexScale"] / 32767).tolist()
        ext["bb" + end] = mesh["BoneBindings"][0]["OBB" + end] = coords


def _current(wet, path):
    # A sub-texel channel may have no adjacent wet samples, hence no velocity to normalize.
    if (wet[1:] & wet[:-1]).any() or (wet[:, 1:] & wet[:, :-1]).any():
        velocity = liquid.flow(~wet)
    else:
        velocity = np.zeros((*wet.shape, 2), np.float32)
    levels = liquid.dt._dds_levels(liquid.flow_pixels(velocity), SIDE.bit_length(), "DXT1", "RGB")
    liquid.dt.write_texture(path, liquid.FMT_BC1_LIN, SIDE, SIDE, levels)


def emit(name: str, blocks: dict[tuple[int, int, float], list[np.ndarray]], wet: np.ndarray, out: Path, *,
         namespace="water", preset=PRESET, model=RIVER, flow_suffix="/rive_flow.texture", transmission=0.05,
         foam=0.08, lift=0.015, write_flow=None, direction=np.pi / 2,
         shallow_rgba=None, normal_intensity=None) -> None:
    """Write frag.json and private assets to a fresh fragment directory.

    (block_x, block_z, floor entity y) -> batches of upward (n, 3, 2) x,z triangles in absolute
    DS1 cells. Blocks span 64 cells. wet[z, x] covers the layout at four texels per cell.
    Use a single-mesh WaterMaterial donor. For a constant current pass flow_suffix=None.
    A custom write_flow(wet, path) writes the .texture. Set direction in radians for its encoding.
    Leave shallow_rgba (four channels in [0, 1]) and normal_intensity unset to retain donor values.
    """
    if not all(re.fullmatch("[a-z0-9][a-z0-9_-]*", s) for s in (name, namespace)):
        raise ValueError("expected lowercase map and namespace slugs")
    if wet.shape != (SIDE, SIDE) or wet.dtype != bool:
        raise ValueError(f"expected a boolean {SIDE} by {SIDE} wet mask")
    if not blocks:
        raise ValueError("expected at least one water block")
    if not 0 < lift < 0.02:
        raise ValueError("water must sit above the floor and below the skirts")
    if not np.isfinite([transmission, foam, direction]).all() or min(transmission, foam) < 0:
        raise ValueError("expected finite direction and nonnegative water depths")
    if out.exists() and any(out.iterdir()):
        raise ValueError(f"water fragment directory is not empty: {out}")

    read = liquid.stock()
    entities = json.loads(read(preset))["entities"]
    like = next((e for e in entities if any(c.get("filename", "").lower() == model.lower() for c in e["components"])), None)
    if like is None:
        raise ValueError(f"{preset} has no entity for {model}")
    gr2, tree = liquid.tree_of(read(liquid.lod0(model)))
    mesh, = tree["Meshes"]
    folder = f"pd2r_{namespace}/{name}"
    texture = f"data/hd/env/texture/{folder}/river_flow.texture"
    paths = _material(tree, texture, flow_suffix, transmission, foam, direction, model=model,
                      shallow_rgba=shallow_rgba, normal_intensity=normal_intensity)
    frag = {"map": name, "add": [], "models": {}, "deps": {"textures": paths}}
    for (bx, bz, band), pieces in blocks.items():
        if not all(isinstance(i, (int, np.integer)) and 0 <= i < liquid.SPAN // liquid.BLOCK for i in (bx, bz)):
            raise ValueError(f"invalid water block {bx}, {bz}")
        band = float(band)
        if not np.isfinite(band):
            raise ValueError("invalid water floor height")
        origin = np.array([bx, bz], dtype=int) * liquid.BLOCK
        # Default just above both floor layers (.04/.05), below skirts (.06), relative to the band.
        # Put y on the entity (640-wide meshes round to .02), moving along the 30-degree view ray.
        dy = lift + band
        ox, oz = origin * liquid.CELL + dy * liquid.VIEW / np.sqrt(2)
        block = f"{bx}_{bz}_{band}".replace(".", "_")
        for i, _ in enumerate(_sheets(mesh, origin, pieces)):
            suffix = f"{block}_part{i}" if i else block
            path = f"data/hd/env/model/{folder}/water_{suffix}.model"
            liquid.save(out, frag, path, model, gr2, tree)
            frag["add"].append(liquid.surface_entity(like, f"{namespace}_water_{suffix}", path, ox, 0.04 + dy, oz))
    if flow_suffix is not None:
        flow_path = out / texture
        flow_path.parent.mkdir(parents=True, exist_ok=True)
        (write_flow or _current)(wet, flow_path)
        if not flow_path.is_file():
            raise ValueError("water flow writer did not produce a texture")
    (out / "frag.json").write_text(json.dumps(frag), "utf-8")

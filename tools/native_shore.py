"""Fit native_water.emit inputs to a single-page floor atlas, including stacked cutouts."""
from pathlib import Path

import numpy as np
from scipy import ndimage as nd

import native_lava as liquid
from assetkit.view.mapview.ds1 import Ds1

FINE = 64
SAMPLES = liquid.tile_pixels(FINE)


def layout(name, mod, export, *, blank=(), candidate=None):
    """Read a single-page floor and verify its cells before fitting or generating."""
    if any(export.glob(f"{name}_x*_floor_atlas.json")):
        raise ValueError(f"{name}: expected a single floor atlas")
    floor = liquid.Floor(name, mod, export)
    return floor, stacks(floor, blank, candidate=candidate)


def main(maps, generate):
    """Parse the map arguments supplied by native_lava_maps.Context.run."""
    import argparse

    parser = argparse.ArgumentParser()
    parser.add_argument("--map", choices=maps, required=True)
    for key in ("mod", "export", "out"):
        parser.add_argument(f"--{key}", type=Path, required=True)
    args = parser.parse_args()
    generate(args.map, args.mod, args.export, args.out)


def emit(name, mod, export, out, layout, paint, *, namespace, ease=0.75, **material):
    """Use the same checked layout for the build as for the driver's atlas probe."""
    import native_water

    floor, cells = layout(name, mod, export)
    blocks, wet = surface(floor, cells, lambda k, a: paint(name, k, a), ease=ease)
    native_water.emit(name, blocks, wet, out, namespace=namespace, **material)


def _covers_cell(faces, cell, layer, step):
    """Undo the layer shift and allow half a packed position step at each corner."""
    origin = np.array(cell) * liquid.CELL + layer * liquid.st.FLOOR_LAYER_LIFT * liquid.st.VIEW_XZ_PER_Y
    local = faces - origin
    corners = np.rint(local / liquid.CELL)
    if not ((corners >= 0) & (corners <= 1) & (abs(local - corners * liquid.CELL) <= step / 2 + 1e-6)).all():
        return False
    # Number the four corners by x + 2*z. The shared edge must be a diagonal.
    a, b = map(set, corners @ [1, 2])
    return len(a | b) == 4 and (a & b) in ({0, 3}, {1, 2})


def _layer_pair(floor, cell, order, heights):
    """Recover both occurrences of one DS1 key from the packed .04/.05 floor lifts (#3674)."""
    if len(order) != 2 or order[0] != order[1]:
        return None
    quads = []
    for chunk in floor.chunks:
        at = (chunk["cell"] == cell).all(axis=1)
        if at.any():
            quads.append((chunk, at))
    if len(quads) != 1:
        return None
    chunk, at = quads[0]
    if at.sum() != 4 or any(abs(liquid.area(t)) <= 0.05 for t in chunk["pos"][at]):
        return None
    mesh, = chunk["tree"]["Meshes"]
    vertices = mesh["PrimaryVertexData"]["Vertices"].obj
    triangles = liquid.ints(mesh["PrimaryTopology"]["Indices16"]).reshape(-1, 3)[at] & 0xFFFF
    step = mesh["ExtendedData"].obj["VertexScale"] / 32767
    y = np.array([[vertices[j]["Position"][1] for j in tri] for tri in triangles])
    if not 0 < step < liquid.st.FLOOR_LAYER_LIFT:
        return None
    pair = []
    for layer in range(2):
        lift = 0.04 + layer * liquid.st.FLOOR_LAYER_LIFT
        faces = (y == round(lift / step)).all(axis=1)
        if faces.sum() != 2 or len(np.unique(triangles[faces])) != 4:
            return None
        if not _covers_cell(chunk["pos"][at][faces], cell, layer, step):
            return None
        keys = chunk["key"][at][faces]
        if keys[0] != keys[1] or keys[0] < 0 or floor.keys[keys[0]][1:3] != order[layer]:
            return None
        pair.append((int(keys[0]), heights[chunk["entity"]]))
    return tuple(pair)


def stacks(floor, blank=(), *, candidate=None):
    """Cell -> (installed tile index, entity height) pairs in visible DS1 order, bottom first.

    Verify the actual UV variants against the layout. Only explicitly blank DT1 keys may
    lack geometry. Floor.ground omits style 20, which is ordinary paving outside Act IV.
    Optional candidate((style, sequence)) filters whole cells after verifying their keys.
    """
    heights = {e["name"]: e["components"][0]["position"]["y"] for e in floor.preset["entities"]
               if e["name"].startswith("mxc_")}
    installed = {}
    for chunk in floor.chunks:
        height = heights[chunk["entity"]]
        for cell, i, tri in zip(chunk["cell"].tolist(), chunk["key"].tolist(), chunk["pos"], strict=True):
            if i < 0 or abs(liquid.area(tri)) <= 0.05:
                continue
            keys = installed.setdefault(tuple(cell), {})
            key = floor.keys[i][1:3]
            if keys.setdefault(key, (i, height)) != (i, height):
                keys[key] = None

    rel = f"pd2r25d/{floor.name}.ds1"
    layers = Ds1.read(Path(__file__).resolve().parents[1] / "files/data/global/tiles" / rel).floors()
    seq = 255 if rel in liquid.st.SEQUENCE_BYTE_MAPS else 63
    result = {}
    for z, x in zip(*np.nonzero(np.any(layers, axis=0))):
        cell = int(x), int(z)
        order = []
        for layer in layers:
            word = int(layer[z, x])
            if not word or word & liquid.st.HIDDEN or liquid.st.hidden_floor(word):
                continue
            style, n = liquid.st.cell_key(word)
            key = style, n & seq
            if key not in blank:
                order.append(key)
        keys = installed.pop(cell, {})
        if set(order) != keys.keys():
            raise ValueError(f"{floor.name}: different floor at {cell}")
        # Stacked dry paving can use two variants of the same key (market2).
        # UV centres alone cannot recover their order. Never guess at a crossing.
        if not order or candidate is not None and not any(map(candidate, order)):
            continue
        if len(order) != len(keys) or None in keys.values():
            pair = _layer_pair(floor, cell, order, heights)
            if pair is None:
                raise ValueError(f"{floor.name}: ambiguous floor variant at {cell}")
            result[cell] = pair
        else:
            result[cell] = tuple(keys[k] for k in order)
    if installed:
        raise ValueError(f"{floor.name}: unexpected floor at {next(iter(installed))}")
    return result


def connected(paint, minimum=32):
    """Keep contiguous patches of a palette colour, dropping isolated shadow pixels."""
    labels, _ = nd.label(paint)
    return paint & (np.bincount(labels.ravel())[labels] >= minimum)


def join_strips(edge, axis, *, at=1.0, caps=()):
    """Lap wet runs by one position step across a floor-band join (#3649).

    The bands coincide in projection before fill rounds each mesh up at its own
    scale. Extend only the exposed edge so that interior holes never move.
    """
    step = liquid.BLOCK / 32767
    ends = np.flatnonzero(np.diff(np.r_[False, edge, False])).reshape(-1, 2)
    for start, end in ends:
        # Two perpendicular strips stop short of the diagonal mesh. Extend
        # one strip into the last square only when all four samples are wet.
        lo, hi = start / FINE, end / FINE + (step if end in caps else 0)
        corners = np.array([[at, lo], [at, hi], [at + step, hi], [at + step, lo]])
        if axis == 1:
            corners = corners[::-1, ::-1]
        yield corners[[[0, 1, 2], [0, 2, 3]]]


def internal_joins(mask, other):
    """Lap only the positive-facing seams between two visible wet bands inside a tile."""
    for axis, (here, there) in enumerate(((mask, other), (mask.T, other.T))):
        seams = here[:, :-1] & there[:, 1:]
        for i in np.flatnonzero(seams.any(axis=0)):
            caps = np.flatnonzero(there[:, i] & (there[:, i + 1] | here[:, i + 1])) if axis == 0 else ()
            yield from join_strips(seams[:, i], axis, at=(i + 1) / FINE, caps=caps)


def edge_caps(pieces, adjacent, height, axis):
    """Where a seam inside this cell meets the edge, cap the external strip."""
    if len(pieces) == 1:
        return []
    # At the strip's far end the next sample on this side must be wet in a
    # different band, and the next sample across the edge must also be wet.
    here = np.logical_or.reduce([m[:, -1] if axis == 0 else m[-1]
                                 for h, (_, m) in pieces.items() if h != height])
    there = np.logical_or.reduce([m[:, 0] if axis == 0 else m[0] for _, m in adjacent.values()])
    return np.flatnonzero(here & there).tolist()


def _split_edges(tris, shared=None):
    """Packing can bend a diagonal. Displacement can bend any edge, even across cells."""
    points = np.unique(tris.reshape(-1, 2) if shared is None else shared, axis=0)
    pending = list(tris[::-1])
    result = []
    while pending:
        a, b, c = pending.pop()
        for _ in range(3):
            dx, dz = b - a
            if shared is not None or (dx and dz):
                x, z = (points - a).T
                inside = points[(x * dz == z * dx) & (x * (x - dx) + z * (z - dz) < 0)]
                if len(inside):
                    m = inside[len(inside) // 2]
                    pending.extend(((m, b, c), (a, m, c)))
                    break
            a, b, c = b, c, a
        else:
            result.append((a, b, c))
    return np.asarray(result, dtype=tris.dtype).reshape(-1, 3, 2)


def _check_block_joins(blocks, boundary, selected):
    """Check the shared parts of selected edges at each unsplit block's packing scale."""
    maxima = {}

    def packed(cell, height, points):
        bx, bz = (i // liquid.BLOCK for i in cell)
        key = bx, bz, height
        origin = np.array([bx, bz]) * liquid.BLOCK
        if key not in maxima:
            # Match _sheets' concatenated extent without copying the whole block.
            extent = max(((p - origin).max() for p in blocks[key] if len(p)), default=None)
            if extent is None:
                raise ValueError(f"expected nonempty (n, 3, 2) water triangles in block {key}")
            maxima[key] = extent * liquid.CELL
        pos = np.zeros((len(points), 3))
        pos[:, ::2] = (points - origin) * liquid.CELL
        _, scale, raw, uv = liquid.pack_vertices(pos, points / liquid.SPAN, maxima[key])
        return origin + raw[:, ::2] * scale / 32767 / liquid.CELL, uv

    def segments(tris, axis, at):
        a = tris.reshape(-1, 2)
        b = np.roll(tris, -1, axis=1).reshape(-1, 2)
        edge = (a[:, axis] == at) & (b[:, axis] == at)
        return np.sort(np.stack([a[edge], b[edge]], axis=1), axis=1)

    for ((x, z), height), tris in boundary.items():
        for axis, neighbour in enumerate(((x + 1, z), (x, z + 1))):
            at = neighbour[axis]
            if at % liquid.BLOCK or ((x, z) not in selected and neighbour not in selected):
                continue
            other = boundary.get((neighbour, height))
            if other is None:
                continue
            tangent = 1 - axis
            right = segments(other, axis, at)
            for edge in segments(tris, axis, at):
                lo, hi = edge[:, tangent]
                for opposite in right:
                    start, end = opposite[:, tangent]
                    if max(lo, start) >= min(hi, end):  # Disjoint water or a single touching corner.
                        continue
                    a, u = packed((x, z), height, edge)
                    b, v = packed(neighbour, height, opposite)
                    if (not np.array_equal(edge, opposite) or not np.array_equal(u, v)
                            or not np.array_equal(a[:, tangent], b[:, tangent])
                            or (a[:, axis] < b[:, axis]).any()):
                        raise ValueError(f"incompatible packed water join {(x, z)} to {neighbour} "
                                         f"at height {height}, segment {lo}..{hi}")


def surface(floor, cells, paint, *, ease=0.75, precise_stacks=(), conform_cells=()):
    """Return blocks and wet for native_water.emit. paint(key, rgba) selects wet source pixels.

    Sample once per variant and triangulate once per distinct stack. An opaque upper
    pixel always hides the lower layer, even when the upper layer is entirely dry.
    Pass stack tuples from cells.values() in precise_stacks to limit their outline
    easing to a quarter sample at fine cutouts. Other stacks keep the usual tolerance.
    For displaced water, conform_cells selects (x, z) tiles whose internal and
    shared edges need matching subdivisions on both sides within each floor band.
    Across blocks, retain the usual overlap but require matching packed along-edge
    positions and UVs for UV-driven waves. This does not weld world-space positions.
    """
    t = liquid.T
    wet = np.zeros((liquid.SPAN * t,) * 2, bool)
    blocks, samples = {}, {}

    def sample(i):
        tile = floor.tiles[i]
        opaque = tile[..., 3] >= 128
        water = (opaque & paint(floor.keys[i], tile))[SAMPLES]
        solid = opaque[SAMPLES]
        # Full atlas diamonds end at row 78 of 80. Extend only a supported bottom tip.
        for mask in (water, solid):
            mask[-1, -1] |= mask[-1, -2] and mask[-2, -1]
        return solid, nd.median_filter(water.astype("uint8"), size=3).astype(bool) & water

    def shape(stack):
        visible = {}
        cover = np.zeros((FINE, FINE), bool)
        for i, height in reversed(stack):
            if i not in samples:
                samples[i] = sample(i)
            solid, water = samples[i]
            if water.any():
                if height not in visible:
                    visible[height] = np.zeros_like(cover)
                visible[height] |= water & ~cover
            cover |= solid
            if cover.all():
                break
        flow = np.zeros_like(cover)
        visible = {h: m for h, m in visible.items() if m.any()}
        for mask in visible.values():
            flow |= mask
        pieces = {}
        for height, mask in visible.items():
            # Keep a common sample grid on touching layers. Independently easing
            # their outlines can separate them by more than a packed position step.
            joins = []
            tolerance = min(ease, 0.25) if stack in precise_stacks else ease
            if len(visible) > 1:
                other = flow & ~mask
                if (nd.binary_dilation(mask) & other).any():
                    tolerance = min(ease, 0.25)
                    joins = list(internal_joins(mask, other))
            tris = liquid.outline_tris(mask, mask, tolerance)[:, ::-1]
            if stack in precise_stacks:
                tris = _split_edges(tris)
            tris = tris / FINE
            pieces[height] = (np.concatenate([tris, *joins]) if joins else tris), mask
        return pieces, flow.reshape(t, FINE // t, t, FINE // t).mean((1, 3)) > 0.5

    shapes = {stack: shape(stack) for stack in dict.fromkeys(cells.values())}

    def conform(x, z, height, tris):
        # Only split at existing vertices. Leave the cached variant alone since
        # another occurrence of it may have completely different neighbours.
        selected = (x, z) in conform_cells
        points = [tris.reshape(-1, 2)] if selected else []
        for dx, dz in ((-1, 0), (1, 0), (0, -1), (0, 1)):
            neighbour = x + dx, z + dz
            if neighbour not in cells or not (selected or neighbour in conform_cells):
                continue
            adjacent, _ = shapes[cells[neighbour]]
            if height in adjacent:
                other = adjacent[height][0].reshape(-1, 2) + (dx, dz)
                edge = other[(other[:, 0] == max(dx, 0)) if dx else (other[:, 1] == max(dz, 0))]
                if len(edge):
                    points.append(edge)
        return _split_edges(tris, np.concatenate(points)) if points else tris

    def wet_corner(cell, row, col):
        return cell in cells and any(m[row, col] for _, m in shapes[cells[cell]][0].values())

    boundary = {}
    for (x, z), stack in cells.items():
        pieces, flow = shapes[stack]
        for height, (triangles, mask) in pieces.items():
            block = x // liquid.BLOCK, z // liquid.BLOCK, height
            batch = blocks.setdefault(block, [])
            if conform_cells:
                triangles = conform(x, z, height, triangles)
            batch.append(triangles + (x, z))
            if conform_cells and any(i % liquid.BLOCK in (0, liquid.BLOCK - 1) for i in (x, z)):
                boundary[(x, z), height] = batch[-1]
            for axis, neighbour in enumerate(((x + 1, z), (x, z + 1))):
                # Adjacent blocks start at zero, which is exact at every scale.
                if not neighbour[axis] % liquid.BLOCK or neighbour not in cells:
                    continue
                adjacent, _ = shapes[cells[neighbour]]
                for band, (_, other) in adjacent.items():
                    if band != height:
                        edge = mask[:, -1] & other[:, 0] if axis == 0 else mask[-1] & other[0]
                        caps = edge_caps(pieces, adjacent, height, axis)
                        if (axis == 0 and edge[-1] and (z + 1) % liquid.BLOCK
                                and wet_corner((x, z + 1), 0, -1) and wet_corner((x + 1, z + 1), 0, 0)):
                            caps.append(FINE)
                        batch.extend(strip + (x, z) for strip in join_strips(edge, axis, caps=caps))
        wet[z * t:(z + 1) * t, x * t:(x + 1) * t] = flow
    if boundary:
        _check_block_joins(blocks, boundary, conform_cells)
    return blocks, wet

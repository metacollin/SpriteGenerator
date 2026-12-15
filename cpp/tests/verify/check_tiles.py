#!/usr/bin/env python3
"""Checks the files that `tilegen set` and `tilegen bake` write, with code
that shares nothing with the generator.

    check_tiles.py DIR [DIR ...]

For every baked map in DIR (a <base>.json of kind "map"):
  * the map is put together from the sheets and tables of the JSON alone:
    every tile from its cell, the layers over one another, the things at
    their places. Frame 0 must equal <base>_map.png and every frame the
    frame of <base>_anim.png, pixel for pixel;
  * the tables hold together: every place names a tile or is empty (-1:
    nothing is drawn there), every tile is used, shows something and is
    listed once, every cell of a sheet belongs to one tile, things lie apart
    on their sheet;
  * the files for Tiled say the same: the numbers in the layers of <base>.tmx
    lead to the same tiles (no tile where the place is empty), the animations
    of the .tsx files are the frames of the JSON, and the picture layer is all
    the things by themselves.
  * a layer of a line (kind "lines") holds at every place the tile whose mask
    is the place's neighbours on the line (N 1, E 2, S 4, W 8): the usual rule
    of autotiles, worked out here from the table alone; and a pipe or a
    conduit meets the objects it ends beside: a place of a pipe with one
    neighbour on it, next to the ground of a boiler, a tank, an engine or a
    machine (the objects of the JSON), or a place of a conduit next to that
    of a console, a rack, a coil or a machine (or of a thing of a record whose
    "takes" says that line, or both), has the side toward it in its
    mask too, straight on if one stands there, else the first of east, south,
    west and north where one does (into() below); its fittings and the
    patterns of its middles lie on straight tiles only, never both on one; the
    layer of what stands (kind "standing": the buildings and the objects) and
    that of poles (cut from what is drawn whole) have no two tiles alike;
  * the objects lie on the map, no two on one tile and none on a tile that a
    building stands on (its "ground"), each of a size its kind may have (a
    tile of an object's ground is a metre across and two back: most kinds
    stand on one row of tiles; a thing of a record, which the JSON lists with
    its role, stands on one to three tiles across and one to three back), and
    the map for Tiled lists them in an object group, each with its kind, its
    rectangle in pixels and its choices;
  * every building has one door, the first of its openings, and its openings
    lie inside its rectangle; a house has a plan and parts that a house may
    have, a hall, a module or a rampart the parts that its kind may have.
For every static set of a line (a <base>.json of kind "lines"):
  * the tiles are the 16 shapes, the fittings and the patterns of each
    straight shape; every tile is in the cell that the formula of the JSON
    gives, in every frame; the cell of mask 0 is empty and every other one
    shows something;
  * the small maps of <base>_sample.json, put together from the sheet with
    line_cell() below (a tile's mask is its neighbours on the line), equal the
    pictures that the generator drew whole;
  * <base>.tsx holds an edge set (a Wang set of type "edge") with one colour,
    the line: every tile is there with the edges its mask crosses, and the
    tiles that move have the frames of the formula.
For every static set (a <base>.json of kind "set"):
  * the sheet has the size that the numbers of the JSON give;
  * the small maps of <base>_sample.json, put together from the sheet with
    set_cell() below, equal the pictures that the generator drew whole (one
    map for every pair of grounds, in frame 0 and, if the set moves, frame 3;
    in a classic set they show all sixteen tiles of every pair);
  * <base>.tsx (classic sets): every tile has the corners that its place on
    the sheet stands for, and the tiles that move have the frames of the
    formula.

set_cell() and baked_cell() are the whole of what a game needs to find its
tiles: take them as the reference when you write the same in another language.

Exit status 0 when everything matches. Requires Pillow.
"""
import json
import os
import sys
import xml.etree.ElementTree as ET

from PIL import Image

# ---------------------------------------------------------------- lookups ----


def set_cell(meta, grounds, codes, variant, frame=0):
    """The cell of a tile on the sheet of a static set; None if the set has no such tile.

    meta: the JSON of the set. grounds, codes: the values at the corners
    NW, NE, SW, SE of the tile. The cell lies at column cell % columns and
    row cell // columns of the sheet, in tiles.
    """
    kinds = sorted(set(grounds))
    c = meta["codes"]
    if len(kinds) > 2 or any(code >= c for code in codes):
        return None
    for block in meta["blocks"]:
        if block["variant"] != variant % meta["variants"]:
            continue
        if len(kinds) == 2 and [block["low"], block["high"]] != kinds:
            continue
        if len(kinds) == 1 and kinds[0] not in (block["low"], block["high"]):
            continue
        nw, ne, sw, se = (1 if g == block["high"] else 0 for g in grounds)
        number = ne + 2 * se + 4 * sw + 8 * nw
        combination = ((codes[0] * c + codes[1]) * c + codes[2]) * c + codes[3]
        unit = block["unit"] + (frame % block["frames"]) * c ** 4 + combination
        return (unit // meta["span"]) * meta["columns"] + 16 * (unit % meta["span"]) + number
    return None


def line_cell(meta, mask, variant, pattern=0, frame=0):
    """The cell of a tile of a line on the sheet of its static set.

    mask: the sides the line leaves the tile by, N 1, E 2, S 4, W 8 (its
    neighbours on the line). variant: its fitting, 0 for none; pattern: the
    pattern of its middle, 0 for the plain one. Both count on a straight tile
    only (mask 5 or 10), and a pattern only where there is no fitting.
    """
    if mask not in (5, 10):
        variant = pattern = 0
    if variant:
        pattern = 0
    if variant:
        index = 16 + 2 * (variant - 1) + (1 if mask == 10 else 0)
    elif pattern:
        index = 16 + 2 * len(meta["fittings"]) + 2 * (pattern - 1) + (1 if mask == 10 else 0)
    else:
        index = mask
    return (frame % meta["frames"]) * meta["cells_per_frame"] + index


def mask_of(on, i, j):
    """The mask of tile (i, j) of a line: its neighbours on it. on[j][i] is True where the line is."""
    h, w = len(on), len(on[0])
    at = lambda x, y: 0 <= x < w and 0 <= y < h and on[y][x]
    if not at(i, j):
        return 0
    return (1 if at(i, j - 1) else 0) | (2 if at(i + 1, j) else 0) | (4 if at(i, j + 1) else 0) | (8 if at(i - 1, j) else 0)


# The kinds of object that a line runs on into, where it ends beside them: a pipe, a conduit.
TAKES = {"pipe": ("boiler", "tank", "engine", "machine"), "conduit": ("console", "rack", "coil", "machine")}

# The sizes an object of each kind may have, in tiles (widths, then heights): what stands is seen with its tops at a
# half, so a tile of an object's ground is a metre across and two back, and the kinds stand on one row of tiles, or two
# for a tank three metres across or a deep machine.
SIZES = {"crate": ((1, 1), (1, 1)), "barrel": ((1, 1), (1, 1)), "lamp": ((1, 1), (1, 1)), "sign": ((1, 2), (1, 1)),
         "goods": ((1, 3), (1, 1)), "boiler": ((2, 4), (1, 1)), "tank": ((1, 3), (1, 2)), "engine": ((2, 3), (1, 1)),
         "machine": ((1, 4), (1, 2)), "console": ((1, 3), (1, 1)), "rack": ((1, 4), (1, 1)), "antenna": ((1, 2), (1, 1)),
         "coil": ((1, 2), (1, 1))}


def into(on, objects, i, j, line="pipe"):
    """The side by which the end of a line (a pipe, a conduit) at (i, j) runs on into an object beside it: 0 if it is
    no end, or if no object that takes such a line stands beside it. on[j][i] is True where the line is; objects as
    the JSON lists them."""
    h, w = len(on), len(on[0])
    at = lambda x, y: 0 <= x < w and 0 <= y < h and on[y][x]
    ways = [(0, -1), (1, 0), (0, 1), (-1, 0)]  # N E S W: the bits 1, 2, 4, 8
    near = [s for s, (dx, dy) in enumerate(ways) if at(i + dx, j + dy)]
    if not at(i, j) or len(near) != 1:
        return 0
    kinds = TAKES.get(line, ())
    def taker(o):
        # (a thing of a record says what runs on into it: a pipe, a conduit, or both)
        if "role" in o:
            return o.get("takes") in (line, "both")
        return o["kind"] in kinds
    def takes(x, y):
        return any(taker(o) and o["x"] <= x < o["x"] + o["w"] and o["y"] <= y < o["y"] + o["h"] for o in objects)
    frm = near[0]
    for s in [(frm + 2) % 4, 1, 2, 3, 0]:
        if s != frm and takes(i + ways[s][0], j + ways[s][1]):
            return 1 << s
    return 0


def baked_cell(meta, layer, i, j, frame=0):
    """The cell on the sheet of a layer of a baked map for the tile at column i, row j.

    None where nothing is drawn (the open air of a side view).
    """
    of = meta["layers"][layer]
    tile = of["map"][j * meta["width"] + i]
    if tile == meta["empty"]:
        return None
    cells = of["tiles"][tile]["cells"]
    return cells[frame % len(cells)]


# --------------------------------------------------------------- pictures ----


class Picture:
    """RGBA pixels, straight alpha."""

    def __init__(self, width, height, data=None):
        self.w, self.h = width, height
        self.px = bytearray(data) if data is not None else bytearray(4 * width * height)

    @staticmethod
    def load(path):
        im = Image.open(path).convert("RGBA")
        return Picture(im.width, im.height, im.tobytes())

    def copy_from(self, src, sx, sy, w, h, dx, dy):
        """Copies a rectangle of src, as it is."""
        for row in range(h):
            a = 4 * ((sy + row) * src.w + sx)
            b = 4 * ((dy + row) * self.w + dx)
            self.px[b:b + 4 * w] = src.px[a:a + 4 * w]

    def over(self, src, x=0, y=0):
        """Draws src over this picture with its top left corner at (x, y).

        The generator mixes in whole numbers, and so does this: a pixel that
        is partly transparent leaves `rest` of what lies under it.
        """
        d, s = self.px, src.px
        for row in range(max(0, -y), min(src.h, self.h - y)):
            first, last = max(0, -x), min(src.w, self.w - x)
            if first >= last:
                continue
            a = 4 * (row * src.w + first)
            b = 4 * ((y + row) * self.w + x + first)
            line = s[a:a + 4 * (last - first)]
            alphas = line[3::4]
            if alphas.count(255) == len(alphas):
                d[b:b + len(line)] = line
                continue
            if alphas.count(0) == len(alphas):
                continue
            for k in range(last - first):
                sa = alphas[k]
                if sa == 0:
                    continue
                p, q = a + 4 * k, b + 4 * k
                da = d[q + 3]
                if sa == 255 or da == 0:
                    d[q:q + 4] = s[p:p + 4]
                    continue
                rest = da * (255 - sa)
                total = sa * 255 + rest
                for ch in range(3):
                    d[q + ch] = (s[p + ch] * sa * 255 + d[q + ch] * rest + total // 2) // total
                d[q + 3] = (total + 127) // 255

    def crop(self, x, y, w, h):
        """The bytes of a rectangle, row by row."""
        return b"".join(bytes(self.px[4 * ((y + v) * self.w + x):4 * ((y + v) * self.w + x + w)]) for v in range(h))

    def blank(self, x, y, w, h):
        """True if every pixel of the rectangle is fully transparent."""
        for v in range(y, y + h):
            start = (v * self.w + x) * 4
            if any(self.px[start + 3:start + w * 4:4]):
                return False
        return True

    def differing(self, other):
        """How many pixels differ, and by how much at most; (-1, 0) for pictures of two sizes."""
        if (self.w, self.h) != (other.w, other.h):
            return -1, 0
        if self.px == other.px:
            return 0, 0
        count = most = 0
        a, b = self.px, other.px
        for k in range(0, len(a), 4):
            if a[k:k + 4] != b[k:k + 4]:
                count += 1
                most = max(most, max(abs(a[k + ch] - b[k + ch]) for ch in range(4)))
        return count, most


def frames_of(path):
    im = Image.open(path)
    out, durations = [], []
    for k in range(getattr(im, "n_frames", 1)):
        im.seek(k)
        durations.append(im.info.get("duration"))
        rgba = im.convert("RGBA")
        out.append(Picture(rgba.width, rgba.height, rgba.tobytes()))
    return out, durations


class Checker:
    def __init__(self):
        self.errors = 0

    def fail(self, message):
        print("FAIL:", message)
        self.errors += 1

    def expect(self, condition, message):
        if not condition:
            self.fail(message)
        return bool(condition)


# -------------------------------------------------------------- baked maps ----


def draw_layer(meta, layer, sheet, frame, cell_of):
    """One layer of tiles on an empty picture."""
    T, W, H = meta["tile"], meta["width"], meta["height"]
    columns = meta["layers"][layer]["columns"]
    out = Picture(W * T, H * T)
    for j in range(H):
        for i in range(W):
            cell = cell_of(layer, i, j, frame)
            if cell is not None:
                out.copy_from(sheet, (cell % columns) * T, (cell // columns) * T, T, T, i * T, j * T)
    return out


def draw_things(meta, sheet, onto):
    things = meta["things"]
    cuts = []
    for kind in things["kinds"]:
        cut = Picture(kind["w"], kind["h"])
        cut.copy_from(sheet, kind["x"], kind["y"], kind["w"], kind["h"], 0, 0)
        cuts.append(cut)
    for thing, x, y in things["placed"]:
        kind = things["kinds"][thing]
        onto.over(cuts[thing], x - kind["foot_x"], y - kind["foot_y"])


def draw_map(meta, sheets, things_sheet, frame, cell_of=None):
    """The whole map from sheets and tables, as a game draws it."""
    T, W, H = meta["tile"], meta["width"], meta["height"]
    out = Picture(W * T, H * T)
    for layer in range(len(meta["layers"])):
        out.over(draw_layer(meta, layer, sheets[layer], frame, cell_of or (lambda l, i, j, f: baked_cell(meta, l, i, j, f))))
        if meta["things"] and meta["things"]["after_layer"] == layer:
            draw_things(meta, things_sheet, out)
    return out


def check_map(ck, folder, name, meta):
    base = name[:-5]
    T, W, H = meta["tile"], meta["width"], meta["height"]
    where = os.path.join(folder, base)
    empty = meta["empty"]
    ck.expect(empty == -1, f"{where}: an empty place is written as {empty}, not -1")
    sheets = []
    for layer in meta["layers"]:
        sheet = Picture.load(os.path.join(folder, layer["image"]))
        sheets.append(sheet)
        columns = layer["columns"]
        ck.expect(sheet.w == columns * T and sheet.h % T == 0 and sheet.h >= T, f"{where}: the sheet of layer {layer['name']} is {sheet.w} x {sheet.h}, not {columns} tiles wide")
        cells = sorted(c for tile in layer["tiles"] for c in tile["cells"])
        ck.expect(cells == list(range(len(cells))), f"{where}, layer {layer['name']}: the cells of the tiles are not 0 to {len(cells) - 1}, each once")
        ck.expect(len(cells) <= columns * (sheet.h // T), f"{where}, layer {layer['name']}: more cells than the sheet has")
        ck.expect(all(tile["cells"][0] == k for k, tile in enumerate(layer["tiles"])), f"{where}, layer {layer['name']}: frame 0 of tile k is not cell k")
        ck.expect(len(layer["map"]) == W * H, f"{where}, layer {layer['name']}: the table has {len(layer['map'])} places for {W} x {H} tiles")
        ck.expect(sorted(set(layer["map"]) - {empty}) == list(range(len(layer["tiles"]))), f"{where}, layer {layer['name']}: not every tile is used, or a place names none")
        if layer.get("kind", "ground") in ("standing", "poles"):
            # cut from what stands (or the poles) drawn whole: no two tiles look alike in every frame
            looks = {tuple(sheet.crop((c % columns) * T, (c // columns) * T, T, T) for c in tile["cells"]) for tile in layer["tiles"]}
            ck.expect(len(looks) == len(layer["tiles"]), f"{where}, layer {layer['name']}: {len(layer['tiles']) - len(looks)} tiles look like others")
        elif layer["kind"] == "lines":
            # a line: its tiles named by their masks and fittings, each once; at every place the mask that its neighbours on the line give
            ids = {(tile["mask"], tile["variant"], tile["pattern"]) for tile in layer["tiles"]}
            ck.expect(len(ids) == len(layer["tiles"]), f"{where}, layer {layer['name']}: {len(layer['tiles']) - len(ids)} tiles are listed twice")
            ck.expect(all(tile["variant"] == 0 or tile["mask"] in (5, 10) for tile in layer["tiles"]), f"{where}, layer {layer['name']}: a fitting on a tile that is not straight")
            ck.expect(all(0 <= tile["variant"] <= len(layer["fittings"]) for tile in layer["tiles"]), f"{where}, layer {layer['name']}: a fitting it has not")
            ck.expect(all(tile["pattern"] == 0 or (tile["mask"] in (5, 10) and tile["variant"] == 0) for tile in layer["tiles"]),
                      f"{where}, layer {layer['name']}: a pattern on a tile that is not straight, or with a fitting")
            ck.expect(all(0 <= tile["pattern"] < layer["patterns"] for tile in layer["tiles"]), f"{where}, layer {layer['name']}: a pattern it has not")
            on = [[layer["map"][j * W + i] != empty for i in range(W)] for j in range(H)]
            line = layer.get("line")
            objects = meta.get("objects", []) if line in TAKES else []
            wrong = sum(1 for j in range(H) for i in range(W)
                        if on[j][i] and layer["tiles"][layer["map"][j * W + i]]["mask"] != mask_of(on, i, j) | into(on, objects, i, j, line))
            ck.expect(wrong == 0, f"{where}, layer {layer['name']}: {wrong} places hold a tile of another shape than their neighbours give")
            meets = sum(1 for j in range(H) for i in range(W) if into(on, objects, i, j, line))
            if meets:
                print(f"  {where}, layer {layer['name']}: the {line} runs on into the objects it ends beside at {meets} places")
        else:
            ids = {(tuple(tile["grounds"]), tuple(tile["codes"]), tile["variant"]) for tile in layer["tiles"]}
            ck.expect(len(ids) == len(layer["tiles"]), f"{where}, layer {layer['name']}: {len(layer['tiles']) - len(ids)} tiles are listed twice")
        blank = [sheet.blank((c % columns) * T, (c // columns) * T, T, T) for c in range(columns * (sheet.h // T))]
        nothing = sum(all(blank[c] for c in tile["cells"] if c < len(blank)) for tile in layer["tiles"])
        ck.expect(nothing == 0, f"{where}, layer {layer['name']}: {nothing} tiles on the sheet show nothing")
        ck.expect(all(blank[len(cells):]), f"{where}, layer {layer['name']}: a cell beyond the last tile shows something")
        ck.expect(all(len(tile["cells"]) in (1, meta["frames"]) or meta["frames"] % len(tile["cells"]) == 0 for tile in layer["tiles"]),
                  f"{where}, layer {layer['name']}: a tile's loop does not go into the loop of the map")
    things = meta["things"]
    things_sheet = None
    if things:
        things_sheet = Picture.load(os.path.join(folder, things["image"]))
        boxes = [(k["x"], k["y"], k["x"] + k["w"], k["y"] + k["h"]) for k in things["kinds"]]
        ck.expect(all(0 <= x0 < x1 <= things_sheet.w and 0 <= y0 < y1 <= things_sheet.h for x0, y0, x1, y1 in boxes), f"{where}: a thing lies outside the sheet of things")
        apart = all(a[2] < b[0] or b[2] < a[0] or a[3] < b[1] or b[3] < a[1] for n, a in enumerate(boxes) for b in boxes[n + 1:])
        ck.expect(apart, f"{where}: two things touch on the sheet of things")
        ck.expect(sorted(set(p[0] for p in things["placed"])) == list(range(len(boxes))), f"{where}: not every thing of the sheet is placed, or a place names none")
        ck.expect(0 <= things["after_layer"] < len(meta["layers"]), f"{where}: the things come after a layer that is not there")

    # The buildings: one door, the first of their openings, which lie inside their rectangles; a house's plan and parts,
    # the parts of the other kinds.
    for b in meta["buildings"]:
        name = f"the {b['kind']} at {b['x']}, {b['y']}"
        openings = b["openings"]
        doors = sum(1 for o in openings if o["door"])
        ck.expect(doors == 1 and openings[0]["door"], f"{where}: {name} has {doors} doors, and the first of its openings is not one")
        x0, y0, x1, y1 = b["x"] * T, b["y"] * T, (b["x"] + b["w"]) * T, (b["y"] + b["h"]) * T
        inside = all(x0 <= o["box"][0] < o["box"][2] <= x1 and y0 <= o["box"][1] < o["box"][3] <= y1 for o in openings)
        ck.expect(inside, f"{where}: an opening of {name} lies outside its rectangle")
        if b["kind"] == "house":
            known = ("wing", "wing behind", "annex", "porch", "tower", "turret")
            ck.expect(b.get("plan") in ("block", "ell", "tee", "you", "tower") and all(p in known for p in b["parts"]),
                      f"{where}: {name} has the plan {b.get('plan')} and the parts {b.get('parts')}")
            # its wings or its tower as its plan has them, and as many kinds of more parts as it says (a pair of annexes on a tee or a you)
            plan, parts = b.get("plan"), b["parts"]
            wings = {"ell": 1, "tee": 1, "you": 2}.get(plan, 0)
            more = set(parts) - {"wing", "tower"}
            ck.expect(parts.count("wing") == wings and parts.count("tower") == (plan == "tower") and len(more) == int(b.get("adds", "0")),
                      f"{where}: {name} of plan {plan} with {b.get('adds')} more parts has the parts {parts}")
        elif b["kind"] in ("hall", "module"):
            # up to three additions, each once (a hall has an entrance block or a canopy over its door, not both)
            known = ("office", "lean-to", "entrance", "canopy") if b["kind"] == "hall" else ("wing", "airlock", "dome", "mast")
            parts = b["parts"]
            ck.expect(all(p in known for p in parts) and len(set(parts)) == len(parts) <= 3 and not ("entrance" in parts and "canopy" in parts),
                      f"{where}: {name} has the parts {parts}")
        elif b["kind"] == "rampart":
            # its gatehouse, then a tower for each it has between its corners
            parts = b["parts"]
            ck.expect(len(parts) >= 1 and parts[0] in ("gatehouse", "gatehouse with towers") and all(p == "wall tower" for p in parts[1:]),
                      f"{where}: {name} has the parts {parts}")

    # The objects: on the map, no two on one tile, none on the ground of a building.
    objects = meta.get("objects", [])
    taken = {}
    for b in meta["buildings"]:
        for x0, y0, x1, y1 in b["ground"]:
            for j in range(y0, y1):
                for i in range(x0, x1):
                    taken[(i, j)] = f"the {b['kind']} at {b['x']}, {b['y']}"
    for o in objects:
        name = f"the {o['kind']} at {o['x']}, {o['y']}"
        ck.expect(o["w"] >= 1 and o["h"] >= 1 and 0 <= o["x"] and o["x"] + o["w"] <= W and 0 <= o["y"] and o["y"] + o["h"] <= H, f"{where}: {name} does not lie on the map")
        # (a thing of a record, which the JSON lists with its role, stands on 1 x 1 to 3 x 3 tiles)
        (w0, w1), (h0, h1) = ((1, 3), (1, 3)) if "role" in o else SIZES.get(o["kind"], ((0, -1), (0, -1)))
        ck.expect(w0 <= o["w"] <= w1 and h0 <= o["h"] <= h1, f"{where}: {name} is {o['w']} x {o['h']} tiles, not a size its kind may have")
        for j in range(o["y"], o["y"] + o["h"]):
            for i in range(o["x"], o["x"] + o["w"]):
                ck.expect((i, j) not in taken, f"{where}: {name} stands on a tile of {taken.get((i, j))}")
                taken[(i, j)] = name

    # The map from the JSON, against the pictures the generator wrote.
    whole = draw_map(meta, sheets, things_sheet, 0)
    count, _ = whole.differing(Picture.load(where + "_map.png"))
    ck.expect(count == 0, f"{where}: the map put together from sheets and tables differs from {base}_map.png in {count} pixels")
    frames = 1
    if meta["frames"] > 1:
        shown, durations = frames_of(where + "_anim.png")
        frames = len(shown)
        ck.expect(frames == meta["frames"], f"{where}_anim.png has {frames} frames, the map has {meta['frames']}")
        ck.expect(all(abs((d or 0) - meta["frame_ms"]) <= 1 for d in durations), f"{where}_anim.png: its frames last {durations[:3]} ms, not {meta['frame_ms']}")
        for f in range(min(frames, meta["frames"])):
            count, _ = (whole if f == 0 else draw_map(meta, sheets, things_sheet, f)).differing(shown[f])
            ck.expect(count == 0, f"{where}: frame {f} put together from sheets and tables differs from {base}_anim.png in {count} pixels")
    else:
        ck.expect(not os.path.exists(where + "_anim.png") or len(frames_of(where + "_anim.png")[0]) == 1, f"{where}: nothing moves, but there is an animation")

    # The files for Tiled.
    tmx = ET.parse(where + ".tmx").getroot()
    ck.expect(tmx.tag == "map" and tmx.get("orientation") == "orthogonal" and tmx.get("infinite") == "0", f"{where}.tmx is not an orthogonal map of fixed size")
    ck.expect((int(tmx.get("width")), int(tmx.get("height")), int(tmx.get("tilewidth")), int(tmx.get("tileheight"))) == (W, H, T, T), f"{where}.tmx: another size than the JSON")
    tilesets = []  # (firstgid, columns, tiles, sheet, animations)
    for ts in tmx.findall("tileset"):
        tsx = ET.parse(os.path.join(folder, ts.get("source"))).getroot()
        image = tsx.find("image")
        sheet = Picture.load(os.path.join(folder, image.get("source")))
        ck.expect((int(image.get("width")), int(image.get("height"))) == (sheet.w, sheet.h), f"{ts.get('source')}: the size of its picture is not that of the file")
        ck.expect(int(tsx.get("tilewidth")) == T and int(tsx.get("tileheight")) == T, f"{ts.get('source')}: its tiles are not {T} pixels")
        columns, count = int(tsx.get("columns")), int(tsx.get("tilecount"))
        ck.expect(columns * T == sheet.w and count == columns * (sheet.h // T), f"{ts.get('source')}: {count} tiles in rows of {columns} on a picture of {sheet.w} x {sheet.h}")
        animations = {}
        for tile in tsx.findall("tile"):
            frames_ = tile.find("animation").findall("frame")
            ck.expect(all(int(f.get("duration")) == meta["frame_ms"] for f in frames_), f"{ts.get('source')}: a frame does not last {meta['frame_ms']} ms")
            animations[int(tile.get("id"))] = [int(f.get("tileid")) for f in frames_]
        tilesets.append((int(ts.get("firstgid")), columns, count, sheet, animations))
    ck.expect(len(tilesets) == len(meta["layers"]), f"{where}.tmx names {len(tilesets)} tilesets for {len(meta['layers'])} layers")
    ck.expect(all(a[0] + a[2] <= b[0] for a, b in zip(tilesets, tilesets[1:])) and (not tilesets or tilesets[0][0] == 1), f"{where}.tmx: the numbers of its tilesets overlap")
    tiled = Picture(W * T, H * T)
    drawn = 0
    for element in tmx:
        if element.tag == "layer":
            data = element.find("data")
            ck.expect(data.get("encoding") == "csv", f"{where}.tmx: a layer that is not written as CSV")
            gids = [int(v) for v in data.text.replace("\n", "").split(",")]
            if not ck.expect(len(gids) == W * H and drawn < len(meta["layers"]), f"{where}.tmx: layer {element.get('name')} has {len(gids)} tiles"):
                continue
            ck.expect(element.get("name") == meta["layers"][drawn]["name"], f"{where}.tmx: layer {drawn} is called {element.get('name')}")
            layer = Picture(W * T, H * T)
            json_tiles = meta["layers"][drawn]["tiles"]
            wrong = 0
            for n, gid in enumerate(gids):
                entry = meta["layers"][drawn]["map"][n]
                if gid == 0 or entry == empty:  # no tile there
                    wrong += (gid == 0) != (entry == empty)
                    continue
                first, columns, count, sheet, animations = max((t for t in tilesets if t[0] <= gid), key=lambda t: t[0])
                local = gid - first
                tile = json_tiles[entry]
                wrong += local != tile["cells"][0] or local >= count or first != tilesets[min(drawn, len(tilesets) - 1)][0]
                wrong += animations.get(local, [local]) != tile["cells"]
                layer.copy_from(sheet, (local % columns) * T, (local // columns) * T, T, T, (n % W) * T, (n // W) * T)
            ck.expect(wrong == 0, f"{where}.tmx, layer {element.get('name')}: {wrong} tiles or animations are not those of the JSON")
            animated = sum(len(t[4]) for t in tilesets[drawn:drawn + 1])
            ck.expect(animated == sum(len(t["cells"]) > 1 for t in json_tiles), f"{where}.tmx, layer {element.get('name')}: {animated} animations in its tileset")
            tiled.over(layer)
            drawn += 1
        elif element.tag == "objectgroup":
            # the objects as Tiled objects: kind, rectangle in pixels, choices; in the order of the JSON
            listed = element.findall("object")
            wrong = 0
            for n, (shown, o) in enumerate(zip(listed, objects)):
                rect = tuple(int(shown.get(a)) for a in ("x", "y", "width", "height"))
                props = {p.get("name"): p.get("value") for p in shown.find("properties").findall("property")}
                want = {k: str(v) for k, v in o.items() if k not in ("kind", "x", "y", "w", "h")}
                wrong += int(shown.get("id")) != n + 1 or shown.get("name") != o["kind"] or shown.get("type") != o["kind"]
                wrong += rect != (o["x"] * T, o["y"] * T, o["w"] * T, o["h"] * T) or props != want
            ck.expect(len(listed) == len(objects) and wrong == 0, f"{where}.tmx: {len(listed)} objects, {wrong} of them not as the JSON has them")
            ck.expect(int(tmx.get("nextobjectid")) == len(objects) + 1, f"{where}.tmx: nextobjectid is {tmx.get('nextobjectid')} for {len(objects)} objects")
        elif element.tag == "imagelayer":
            image = element.find("image")
            picture = Picture.load(os.path.join(folder, image.get("source")))
            ck.expect(things is not None and drawn == things["after_layer"] + 1, f"{where}.tmx: the picture layer is not where the things belong")
            if things:
                alone = Picture(W * T, H * T)
                draw_things(meta, things_sheet, alone)
                count, _ = alone.differing(picture)
                ck.expect(count == 0, f"{where}: {image.get('source')} differs from the things drawn by themselves in {count} pixels")
            tiled.over(picture)
    ck.expect(drawn == len(meta["layers"]), f"{where}.tmx has {drawn} layers of tiles, the JSON {len(meta['layers'])}")
    ck.expect((things is None) == (tmx.find("imagelayer") is None), f"{where}.tmx: a picture layer without things, or things without one")
    ck.expect((len(objects) == 0) == (tmx.find("objectgroup") is None), f"{where}.tmx: an object group without objects, or objects without one")
    # Things that overlap are mixed in another order when they come as one picture: a step of rounding, no more.
    count, most = tiled.differing(whole)
    ck.expect(count >= 0 and most <= 2, f"{where}.tmx: the map as Tiled shows it differs from {base}_map.png in {count} pixels, by up to {most}")
    return f"{base}: map of {W} x {H} tiles, {len(meta['layers'])} layer(s), {frames} frame(s), {len(objects)} objects, {len(things['placed']) if things else 0} things; as Tiled shows it {count} pixels differ by at most {most}"


# -------------------------------------------------------------- line sets ----


def check_line_set(ck, folder, name, meta):
    base = name[:-5]
    where = os.path.join(folder, base)
    T, columns, rows, per = meta["tile"], meta["columns"], meta["rows"], meta["cells_per_frame"]
    sheet = Picture.load(os.path.join(folder, meta["image"]))
    ck.expect((sheet.w, sheet.h) == (columns * T, rows * T), f"{where}: the sheet is {sheet.w} x {sheet.h}, the JSON says {columns} x {rows} tiles of {T}")
    ck.expect(columns == 16 and per % 16 == 0 and rows == meta["frames"] * per // 16, f"{where}: columns, cells_per_frame, frames and rows do not agree")
    fittings, patterns = len(meta["fittings"]), meta["patterns"]
    want = {(m, 0, 0) for m in range(16)} | {(m, v, 0) for m in (5, 10) for v in range(1, fittings + 1)} | {(m, 0, p) for m in (5, 10) for p in range(1, patterns)}
    got = {(t["mask"], t["variant"], t["pattern"]) for t in meta["tiles"]}
    ck.expect(got == want and len(meta["tiles"]) == len(want), f"{where}: the tiles are not the 16 shapes, the {fittings} fittings and the {patterns - 1} patterns of each straight shape")
    blank = lambda c: sheet.blank((c % columns) * T, (c // columns) * T, T, T)
    wrong = 0
    for t in meta["tiles"]:
        cells = [line_cell(meta, t["mask"], t["variant"], t["pattern"], f) for f in range(meta["frames"])]
        wrong += t["cells"] != cells
        wrong += any(blank(c) != (t["mask"] == 0) for c in cells)
    ck.expect(wrong == 0, f"{where}: {wrong} tiles are not in the cells of the formula, or show nothing (or the empty cell shows something)")

    # the sample maps: from the sheet by the lookup, against what the generator drew whole
    maps = 0
    sample_path = where + "_sample.json"
    if ck.expect(os.path.exists(sample_path), f"{sample_path} is missing"):
        sample = json.load(open(sample_path))
        ck.expect(sample["set"] == name, f"{sample_path} belongs to {sample['set']}")
        masks = set()
        for shown in sample["frames"]:
            want_pic = Picture.load(os.path.join(folder, shown["image"]))
            got_pic = Picture(want_pic.w, want_pic.h)
            for m in sample["maps"]:
                on = [[ch == "#" for ch in row] for row in m["lines"]]
                variants = [[int(ch) for ch in row] for row in m["variants"]]
                patterns_of = [[int(ch) for ch in row] for row in m["patterns"]]
                for j in range(m["height"]):
                    for i in range(m["width"]):
                        mask = mask_of(on, i, j)
                        masks.add(mask)
                        if mask:
                            c = line_cell(meta, mask, variants[j][i], patterns_of[j][i], shown["frame"])
                            got_pic.copy_from(sheet, (c % columns) * T, (c // columns) * T, T, T, m["x"] + i * T, m["y"] + j * T)
            count, _ = got_pic.differing(want_pic)
            ck.expect(count == 0, f"{where}: frame {shown['frame']} of the sample maps from the sheet differs from {shown['image']} in {count} pixels")
        maps = len(sample["maps"])
        ck.expect(len(masks) >= 12, f"{sample_path}: the maps show {len(masks)} of the 16 shapes")

    # the tileset for Tiled: an edge set
    tsx_path = where + ".tsx"
    listed = 0
    if ck.expect(os.path.exists(tsx_path), f"{tsx_path} is missing"):
        tsx = ET.parse(tsx_path).getroot()
        image = tsx.find("image")
        ck.expect(image.get("source") == meta["image"] and (int(image.get("width")), int(image.get("height"))) == (sheet.w, sheet.h), f"{tsx_path}: its picture is not the sheet")
        ck.expect((int(tsx.get("tilewidth")), int(tsx.get("columns")), int(tsx.get("tilecount"))) == (T, columns, columns * rows), f"{tsx_path}: another layout than the JSON")
        wangsets = tsx.find("wangsets").findall("wangset")
        ck.expect(len(wangsets) == 1 and wangsets[0].get("type") == "edge", f"{tsx_path}: not one Wang set of the edge kind")
        colours = wangsets[0].findall("wangcolor")
        ck.expect([c.get("name") for c in colours] == [meta["line"]], f"{tsx_path}: the colours are not the line")
        by_cell = {t["cells"][0]: t for t in meta["tiles"]}
        animations = {int(t.get("id")): [int(f.get("tileid")) for f in t.find("animation").findall("frame")] for t in tsx.findall("tile") if t.find("animation") is not None}
        wrong = 0
        for tile in wangsets[0].findall("wangtile"):
            cell = int(tile.get("tileid"))
            wang = [int(v) for v in tile.get("wangid").split(",")]
            t = by_cell.get(cell)
            if t is None or len(wang) != 8 or wang[1::2] != [0, 0, 0, 0]:
                wrong += 1
                continue
            # top, right, bottom, left: 1 where the line crosses that edge
            wrong += wang[0::2] != [1 if t["mask"] & bit else 0 for bit in (1, 2, 4, 8)]
            wrong += meta["frames"] > 1 and animations.get(cell) != t["cells"]
            listed += 1
        ck.expect(wrong == 0, f"{tsx_path}: {wrong} tiles with other edges or frames than their shape")
        ck.expect(listed == len(meta["tiles"]) - 1, f"{tsx_path}: {listed} tiles in the edge set, not every tile with a line")
        fitted = {int(t.get("id")) for t in tsx.findall("tile") if t.get("probability")}
        ck.expect(fitted == {c for c, t in by_cell.items() if t["variant"] > 0}, f"{tsx_path}: the fittings are not the tiles made less likely")
    return f"{base}: line set of {len(meta['tiles'])} tiles ({meta['line']}, {meta['design']}), {meta['frames']} frame(s), {maps} sample maps, {listed} tiles in the edge set"


# -------------------------------------------------------------- static sets ----


def check_set(ck, folder, name, meta):
    base = name[:-5]
    where = os.path.join(folder, base)
    T, columns, rows, span, codes = meta["tile"], meta["columns"], meta["rows"], meta["span"], meta["codes"]
    sheet = Picture.load(os.path.join(folder, meta["image"]))
    ck.expect((sheet.w, sheet.h) == (columns * T, rows * T), f"{where}: the sheet is {sheet.w} x {sheet.h}, the JSON says {columns} x {rows} tiles of {T}")
    ck.expect(columns == 16 * span and rows == -(-meta["units"] // span), f"{where}: columns, rows, span and units do not agree")
    unit = 0
    for block in meta["blocks"]:
        ck.expect(block["unit"] == unit and block["low"] < block["high"], f"{where}: block {block} does not follow the one before it")
        ck.expect(block["frames"] == max(meta["ground_frames"][block["low"]], meta["ground_frames"][block["high"]]), f"{where}: block {block} has another loop than its grounds")
        unit += block["frames"] * codes ** 4
    ck.expect(unit == meta["units"], f"{where}: the blocks have {unit} units, the JSON says {meta['units']}")

    # The sample maps: from the sheet by the lookup, against what the generator drew whole.
    maps = 0
    sample_path = where + "_sample.json"
    if ck.expect(os.path.exists(sample_path), f"{sample_path} is missing"):
        sample = json.load(open(sample_path))
        ck.expect(sample["set"] == name, f"{sample_path} belongs to {sample['set']}")
        for shown in sample["frames"]:
            want = Picture.load(os.path.join(folder, shown["image"]))
            got = Picture(want.w, want.h)
            missing = 0
            shown_tiles = set()
            for m in sample["maps"]:
                grounds = [[int(ch, 16) for ch in row] for row in m["grounds"]]
                code = [[int(ch, 16) for ch in row] for row in m["codes"]]
                variants = [[int(ch, 16) for ch in row] for row in m["variants"]]
                for j in range(m["height"]):
                    for i in range(m["width"]):
                        corners = [(i, j), (i + 1, j), (i, j + 1), (i + 1, j + 1)]  # NW, NE, SW, SE
                        cell = set_cell(meta, [grounds[y][x] for x, y in corners], [code[y][x] for x, y in corners], variants[j][i], shown["frame"])
                        if cell is None:
                            missing += 1
                            continue
                        if len(set(grounds[y][x] for x, y in corners)) == 2:
                            shown_tiles.add((m["low"], m["high"], cell % 16))
                        got.copy_from(sheet, (cell % columns) * T, (cell // columns) * T, T, T, m["x"] + i * T, m["y"] + j * T)
            count, _ = got.differing(want)
            ck.expect(missing == 0 and count == 0, f"{where}: frame {shown['frame']} of the sample maps from the sheet differs from {shown['image']} in {count} pixels ({missing} tiles missing)")
        maps = len(sample["maps"])
        pairs = sorted(set((b["low"], b["high"]) for b in meta["blocks"]))
        if codes == 1:
            ck.expect(len(shown_tiles) == 14 * len(pairs), f"{sample_path}: the maps show {len(shown_tiles)} of the {14 * len(pairs)} tiles of two grounds")
        ck.expect(sorted((m["low"], m["high"]) for m in sample["maps"]) == pairs, f"{sample_path}: not one map for every pair of the set")

    # The tileset for Tiled.
    tsx_path = where + ".tsx"
    listed = 0
    if codes == 1 and ck.expect(os.path.exists(tsx_path), f"{tsx_path} is missing"):
        tsx = ET.parse(tsx_path).getroot()
        image = tsx.find("image")
        ck.expect(image.get("source") == meta["image"] and (int(image.get("width")), int(image.get("height"))) == (sheet.w, sheet.h), f"{tsx_path}: its picture is not the sheet")
        ck.expect((int(tsx.get("tilewidth")), int(tsx.get("columns")), int(tsx.get("tilecount"))) == (T, columns, columns * rows), f"{tsx_path}: another layout than the JSON")
        wangset = tsx.find("wangsets").find("wangset")
        ck.expect(wangset.get("type") == "corner", f"{tsx_path}: the terrain set is not of the corner kind")
        colours = wangset.findall("wangcolor")
        ck.expect([c.get("name") for c in colours] == meta["grounds"], f"{tsx_path}: the colours are not the grounds")
        block_of = {}  # unit -> block, for frame 0
        for block in meta["blocks"]:
            block_of[block["unit"]] = block
        animations = {int(t.get("id")): [int(f.get("tileid")) for f in t.find("animation").findall("frame")] for t in tsx.findall("tile")}
        ck.expect(all(int(f.get("duration")) == meta["frame_ms"] for t in tsx.findall("tile") for f in t.find("animation").findall("frame")), f"{tsx_path}: a frame does not last {meta['frame_ms']} ms")
        wrong = moving = 0
        for tile in wangset.findall("wangtile"):
            cell = int(tile.get("tileid"))
            wang = [int(v) for v in tile.get("wangid").split(",")]
            unit, number = (cell // columns) * span + (cell % columns) // 16, cell % 16
            block = block_of.get(unit)
            if block is None or len(wang) != 8 or wang[0::2] != [0, 0, 0, 0]:
                wrong += 1
                continue
            # top right, bottom right, bottom left, top left; colours count from 1
            ne, se, sw, nw = (w - 1 for w in wang[1::2])
            expect = [block["high"] if number & bit else block["low"] for bit in (1, 2, 4, 8)]
            wrong += [ne, se, sw, nw] != expect
            # the lookup leads to this cell (a tile of one ground lies in several blocks: to one that looks the same)
            found = set_cell(meta, [nw, ne, sw, se], [0, 0, 0, 0], block["variant"])
            if found != cell:
                a, b = Picture(T, T), Picture(T, T)
                a.copy_from(sheet, (cell % columns) * T, (cell // columns) * T, T, T, 0, 0)
                if found is not None:
                    b.copy_from(sheet, (found % columns) * T, (found // columns) * T, T, T, 0, 0)
                wrong += found is None or len({nw, ne, sw, se}) != 1 or a.px != b.px
            loop = max(meta["ground_frames"][g] for g in (nw, ne, sw, se))
            frames = [((unit + f) // span) * columns + 16 * ((unit + f) % span) + number for f in range(loop)]
            wrong += animations.get(cell, [cell]) != frames
            moving += loop > 1
            listed += 1
        ck.expect(wrong == 0, f"{tsx_path}: {wrong} tiles with other corners or frames than their place on the sheet stands for")
        ck.expect(listed == 16 * len(meta["blocks"]) and moving == len(animations), f"{tsx_path}: {listed} tiles listed for {len(meta['blocks'])} blocks, {len(animations)} animations for {moving} tiles that move")
    return f"{base}: set of {16 * meta['units']} tiles ({len(meta['blocks'])} blocks, {codes} code(s)), {maps} sample maps" + (f", {listed} tiles in the .tsx" if listed else "")


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    ck = Checker()
    checked = 0
    for folder in argv[1:]:
        for name in sorted(os.listdir(folder)):
            if not name.endswith(".json"):
                continue
            try:
                meta = json.load(open(os.path.join(folder, name)))
            except ValueError as e:
                ck.fail(f"{os.path.join(folder, name)} is not JSON: {e}")
                continue
            if not isinstance(meta, dict) or "tilegen" not in meta:
                continue
            before = ck.errors
            if meta.get("kind") == "map":
                line = check_map(ck, folder, name, meta)
            elif meta.get("kind") == "set":
                line = check_set(ck, folder, name, meta)
            elif meta.get("kind") == "lines":
                line = check_line_set(ck, folder, name, meta)
            else:
                continue
            checked += 1
            print(("ok    " if ck.errors == before else "WRONG ") + line)
    if checked == 0:
        ck.fail("no tile sets or baked maps found")
    print(f"check_tiles: {checked} checked, {ck.errors} failure(s)")
    return 1 if ck.errors else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))

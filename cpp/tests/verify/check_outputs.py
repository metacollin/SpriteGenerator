#!/usr/bin/env python3
"""Checks spritegen animation outputs with independent decoders.

    check_outputs.py DIR [DIR ...]

For every <seed>.json in DIR (written by --format strip) it verifies:
  * the JSON parses and every frame rectangle lies inside <seed>.png;
  * <seed>.gif (if present): frame count, loop forever, per-frame durations
    (centiseconds, cumulative rounding) and pixels equal to the strip tiles
    (opaque pixels exact, transparent where the tile is transparent);
  * <seed>.apng (if present): frame count, loop forever, durations and
    pixels exactly equal to the strip tiles (RGBA);
  * ffprobe/ffmpeg decode the GIF and APNG without errors and count the
    same number of frames; ImageMagick `identify` lists the GIF frames.
Clip sheets (--clips, JSON version 3) are checked per clip: frame tags in
order, contiguous, one row each, one-shots with "repeat": "1", frame names
"<clip> <i>", durations from the clip's fps, events inside their clip,
unused cells transparent, the origin pivot, and <seed>_<clip>.gif / .apng
against the tiles of their row as above.
Exit status 0 when everything matches. Requires Pillow; ffmpeg and
ImageMagick checks are skipped when the tools are missing.
"""
import json
import math
import os
import shutil
import subprocess
import sys

from PIL import Image


def fail(msg):
    print("FAIL:", msg)
    return 1


def frames_of(path):
    im = Image.open(path)
    out = []
    durations = []
    for i in range(getattr(im, "n_frames", 1)):
        im.seek(i)
        durations.append(im.info.get("duration"))
        out.append(im.convert("RGBA").copy())
    return im, out, durations


def tiles(strip, meta):
    out = []
    for f in meta["frames"]:
        r = f["frame"]
        out.append(strip.crop((r["x"], r["y"], r["x"] + r["w"], r["y"] + r["h"])))
    return out


def same_rgba(a, b, gif):
    if a.size != b.size:
        return False
    pa, pb = a.tobytes(), b.tobytes()
    if not gif:
        return pa == pb
    for i in range(0, len(pa), 4):
        ta = pa[i + 3] < 128
        tb = pb[i + 3] < 128
        if ta != tb:
            return False
        if not ta and pa[i : i + 3] != pb[i : i + 3]:
            return False
    return True


def tool_frames(path):
    if not shutil.which("ffprobe"):
        return None
    r = subprocess.run(
        ["ffprobe", "-v", "error", "-count_frames", "-select_streams", "v:0",
         "-show_entries", "stream=nb_read_frames", "-of", "csv=p=0", path],
        capture_output=True, text=True)
    if r.returncode != 0:
        return -1
    try:
        return int(r.stdout.strip().split(",")[0])
    except ValueError:
        return -1


def ffmpeg_decodes(path):
    if not shutil.which("ffmpeg"):
        return True
    r = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-f", "null", "-"], capture_output=True, text=True)
    return r.returncode == 0 and not r.stderr.strip()


def rnd(x):
    """Rounds half away from zero like std::llround (Python's round() rounds half to even)."""
    return math.floor(x + 0.5) if x >= 0 else -math.floor(-x + 0.5)


def check_anim(path, ref, fps, gif):
    """An animation file against reference tiles; returns the error count."""
    errors = 0
    n = len(ref)
    im, fr, dur = frames_of(path)
    if len(fr) != n:
        return fail(f"{path}: {len(fr)} frames, expected {n}")
    if n > 1 and im.info.get("loop", None) not in (0,):
        errors += fail(f"{path}: loop={im.info.get('loop')}, expected 0 (forever)")
    for i in range(n):
        if not same_rgba(fr[i], ref[i], gif):
            errors += fail(f"{path}: frame {i} differs from the sheet tile")
            break
    if gif:
        expect = [max(2, rnd(100 * (i + 1) / fps) - rnd(100 * i / fps)) * 10 for i in range(n)]
    else:
        expect = [1000.0 / fps] * n
    if any(abs((dur[i] or 0) - expect[i]) > 1 for i in range(n)):
        errors += fail(f"{path}: durations {dur[:4]}... expected {expect[:4]}...")
    t = tool_frames(path)
    if t is not None and t != n:
        errors += fail(f"{path}: ffprobe counted {t} frames, expected {n}")
    if not ffmpeg_decodes(path):
        errors += fail(f"{path}: ffmpeg reported decode errors")
    if gif and shutil.which("identify"):
        r = subprocess.run(["identify", path], capture_output=True, text=True)
        if r.returncode != 0 or len(r.stdout.strip().splitlines()) != n:
            errors += fail(f"{path}: identify lists {len(r.stdout.strip().splitlines())} frames")
    return errors


def ms_durations(n, fps):
    return [max(1, rnd(1000 * (i + 1) / fps) - rnd(1000 * i / fps)) for i in range(n)]


def check_clips(d, seed, meta, strip):
    """A clip sheet (JSON version 3); returns (errors, files checked)."""
    errors = checked = 0
    frames = meta["frames"]
    tags = meta["meta"]["frameTags"]
    sg = meta["meta"]["spritegen"]
    clips = sg["clips"]
    W, H = strip.size
    fw, fh = frames[0]["frame"]["w"], frames[0]["frame"]["h"]
    if len(tags) != len(clips):
        errors += fail(f"{seed}: {len(tags)} frame tags for {len(clips)} clips")
    expect_from = 0
    used = set()
    for row, (tag, clip) in enumerate(zip(tags, clips)):
        name = tag["name"]
        if clip["name"] != name or clip["row"] != row:
            errors += fail(f"{seed}: tag {row} is {name}, clip list says {clip['name']} row {clip['row']}")
        if tag["from"] != expect_from or clip["from"] != tag["from"] or clip["to"] != tag["to"]:
            errors += fail(f"{seed}/{name}: tag range {tag['from']}-{tag['to']} not contiguous / consistent")
        n = tag["to"] - tag["from"] + 1
        if n != clip["frames"]:
            errors += fail(f"{seed}/{name}: {n} frames in the tag, clip says {clip['frames']}")
        if ("repeat" in tag) != (not clip["loop"]) or tag.get("repeat", "1") != "1":
            errors += fail(f"{seed}/{name}: repeat {tag.get('repeat')} for loop={clip['loop']}")
        dur = ms_durations(n, clip["fps"])
        for i in range(n):
            f = frames[tag["from"] + i]
            r = f["frame"]
            if f["filename"] != f"{name} {i}":
                errors += fail(f"{seed}/{name}: frame {i} named {f['filename']!r}")
            if (r["x"], r["y"], r["w"], r["h"]) != (i * fw, row * fh, fw, fh):
                errors += fail(f"{seed}/{name}: frame {i} at {r}, expected column {i} of row {row}")
            if f["duration"] != dur[i]:
                errors += fail(f"{seed}/{name}: frame {i} lasts {f['duration']} ms, expected {dur[i]}")
            used.add((i, row))
        for e in clip["events"]:
            if not 0 <= e["frame"] < n:
                errors += fail(f"{seed}/{name}: event {e['name']} at frame {e['frame']} outside the clip")
        ref = [strip.crop((i * fw, row * fh, (i + 1) * fw, (row + 1) * fh)) for i in range(n)]
        for ext, gif in (".gif", True), (".apng", False):
            path = os.path.join(d, f"{seed}_{name}{ext}")
            if os.path.exists(path):
                errors += check_anim(path, ref, clip["fps"], gif)
                checked += 1
        expect_from += n
    # unused cells are transparent
    for row in range(H // fh):
        for col in range(W // fw):
            if (col, row) in used:
                continue
            cell = strip.crop((col * fw, row * fh, (col + 1) * fw, (row + 1) * fh))
            if cell.getextrema()[3][1] != 0:
                errors += fail(f"{seed}: unused sheet cell ({col}, {row}) is not transparent")
    sl = meta["meta"]["slices"][0]["keys"][0]
    if not (0 <= sl["pivot"]["x"] < fw and 0 < sl["pivot"]["y"] <= fh):
        errors += fail(f"{seed}: pivot {sl['pivot']} outside the frame")
    if (sg["canvas"]["w"] * sg["scale"], sg["canvas"]["h"] * sg["scale"]) != (fw, fh):
        errors += fail(f"{seed}: canvas {sg['canvas']} x {sg['scale']} != frame {fw}x{fh}")
    return errors, checked


def check_dir(d):
    errors = 0
    checked = 0
    for name in sorted(os.listdir(d)):
        if not name.endswith(".json"):
            continue
        seed = name[:-5]
        with open(os.path.join(d, name)) as fh:
            meta = json.load(fh)
        strip = Image.open(os.path.join(d, meta["meta"]["image"])).convert("RGBA")
        W, H = strip.size
        if (W, H) != (meta["meta"]["size"]["w"], meta["meta"]["size"]["h"]):
            errors += fail(f"{seed}: strip size differs from meta.size")
        for f in meta["frames"]:
            r = f["frame"]
            if r["x"] < 0 or r["y"] < 0 or r["x"] + r["w"] > W or r["y"] + r["h"] > H:
                errors += fail(f"{seed}: frame rect outside the image")
        if meta["meta"].get("version") == "3":
            e, c = check_clips(d, seed, meta, strip)
            errors += e
            checked += c
            continue
        ref = tiles(strip, meta)
        fps = meta["meta"]["spritegen"]["fps"]
        for ext, gif in ((".gif", True), (".apng", False)):
            path = os.path.join(d, seed + ext)
            if not os.path.exists(path):
                continue
            errors += check_anim(path, ref, fps, gif)
            checked += 1
    return errors, checked


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    total_err = total = 0
    for d in sys.argv[1:]:
        e, c = check_dir(d)
        total_err += e
        total += c
    print(f"checked {total} animation file(s): {'OK' if total_err == 0 else str(total_err) + ' problem(s)'}")
    return 0 if total_err == 0 and total > 0 else 1


if __name__ == "__main__":
    sys.exit(main())

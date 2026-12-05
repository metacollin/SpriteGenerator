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
Exit status 0 when everything matches. Requires Pillow; ffmpeg and
ImageMagick checks are skipped when the tools are missing.
"""
import json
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
        ref = tiles(strip, meta)
        n = len(ref)
        fps = meta["meta"]["spritegen"]["fps"]
        for ext, gif in ((".gif", True), (".apng", False)):
            path = os.path.join(d, seed + ext)
            if not os.path.exists(path):
                continue
            im, fr, dur = frames_of(path)
            if len(fr) != n:
                errors += fail(f"{path}: {len(fr)} frames, expected {n}")
                continue
            if n > 1 and im.info.get("loop", None) not in (0,):
                errors += fail(f"{path}: loop={im.info.get('loop')}, expected 0 (forever)")
            for i in range(n):
                if not same_rgba(fr[i], ref[i], gif):
                    errors += fail(f"{path}: frame {i} differs from strip tile")
                    break
            if gif:
                expect = [max(2, round(100 * (i + 1) / fps) - round(100 * i / fps)) * 10 for i in range(n)]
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

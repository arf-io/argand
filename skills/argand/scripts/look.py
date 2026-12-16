#!/usr/bin/env python3
"""Render a scene document at several sizes and times, and say what changed.

    skills/argand/scripts/look.py screen.json
    skills/argand/scripts/look.py screen.json --sizes 80x24,120x36,200x56 --times 0,1500,4000
    skills/argand/scripts/look.py screen.json --pack packs/operations.json --out /tmp/look

It writes one PNG for each size and time and a contact sheet for each size
(every time side by side), then prints, for each frame, how many cells
hold a glyph and how many cells differ from the frame before it. Open the
sheets and look at them: this script counts cells, it does not judge a
screen.

The runner is build-scene/scene_json under the current directory, under
$ARGAND_SDK, or the path given with --runner. Pillow is needed for the
pictures; without it the counts are still printed.
"""
import argparse
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", ".."))


def find(relative, given=None):
    candidates = [given] if given else []
    candidates += [os.path.join(os.getcwd(), relative), os.path.join(REPO, relative)]
    if os.environ.get("ARGAND_SDK"):
        candidates.append(os.path.join(os.environ["ARGAND_SDK"], relative))
    for path in candidates:
        if path and os.path.exists(path):
            return path
    return None


def cells(path):
    """A dump as {(x, y): (glyph, foreground, background)}."""
    out = {}
    for line in open(path):
        parts = line.split()
        if len(parts) >= 5:
            out[(int(parts[0]), int(parts[1]))] = (parts[2], parts[3], parts[4])
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("document")
    ap.add_argument("--sizes", default="80x24,120x36,200x56", help="comma-separated COLUMNSxROWS")
    ap.add_argument("--times", default="0,1500,4000", help="comma-separated milliseconds of scene time")
    ap.add_argument("--pack", action="append", default=[], help="a component pack to register (repeatable)")
    ap.add_argument("--out", default=None, help="directory for the pictures (default: a new temporary directory)")
    ap.add_argument("--runner", default=None, help="path to scene_json")
    ap.add_argument("--cell", default="8x17", help="pixels for one cell in the pictures")
    args = ap.parse_args()

    runner = find(os.path.join("build-scene", "scene_json"), args.runner)
    if not runner:
        sys.exit("look: build-scene/scene_json not found. Build it (see skills/argand/references/setup.md) or pass --runner.")
    painter = find(os.path.join("tools", "render", "cells2png.py"))
    try:
        import PIL  # noqa: F401
    except ImportError:
        painter = None
        print("look: Pillow is not installed, so no pictures (pip install pillow); counts only.")

    out = args.out or tempfile.mkdtemp(prefix="argand-look-")
    os.makedirs(out, exist_ok=True)
    name = os.path.splitext(os.path.basename(args.document))[0]
    sizes = [s for s in args.sizes.split(",") if s]
    times = [int(t) for t in args.times.split(",") if t != ""]
    packs = [flag for pack in args.pack for flag in ("--pack", pack)]
    failed = False

    for size in sizes:
        frames, before = [], None
        for t in times:
            dump = os.path.join(out, f"{name}-{size}-{t}.cells")
            done = subprocess.run([runner, args.document, "--size", size, "--time", str(t), "--dump", dump, *packs],
                                  capture_output=True, text=True)
            if done.returncode:
                # The runner says where and why: "step failed: $.colour: Unknown field". Read it.
                print(f"{size:>8} t={t:<6} REFUSED  {done.stderr.strip().splitlines()[-1] if done.stderr.strip() else 'no message'}")
                failed = True
                continue
            now = cells(dump)
            lit = sum(1 for glyph, _, _ in now.values() if glyph != "32")
            changed = "" if before is None else f"  {sum(1 for k in now if now[k] != before.get(k))} cells differ from the frame before"
            warn = "   <-- nearly empty" if lit < 10 else ""
            print(f"{size:>8} t={t:<6} {lit:>6} glyph cells{changed}{warn}")
            before = now
            frames.append(dump)
            if painter:
                subprocess.run([sys.executable, painter, dump, dump[:-6] + ".png", "--cell", args.cell], check=True, capture_output=True)
        if painter and frames:
            sheet = os.path.join(out, f"{name}-{size}.png")
            subprocess.run([sys.executable, painter, *frames, sheet, "--cell", args.cell, "--columns", str(len(frames))],
                           check=True, capture_output=True)
            print(f"         sheet    {sheet}")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()

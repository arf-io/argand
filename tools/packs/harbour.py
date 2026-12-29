#!/usr/bin/env python3
"""The pictures of the postcard exhibit and of the Picture starters: a harbour at dusk, a lighthouse that turns, and a
stamp. All of them are drawn here, from nothing.

    harbour.py            draw them and put them into the exhibit's scene and the starters
    harbour.py FOLDER     write them as files, to look at

Needs Pillow. Another version of it may pack a picture otherwise, so nothing checks that they are the same."""

import base64
import io
import json
import math
import os
import random
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def harbour(w, h, turn=None):
    """The harbour, w by h; `turn`: the lamp is lit and its beam points that way."""
    dice = random.Random(7)
    s, horizon = w / 640, int(h * .62)
    im = Image.new("RGB", (w, h))
    d = ImageDraw.Draw(im)
    for y in range(h):
        t = y / h
        a, b, k = ((24, 18, 64), (246, 120, 84), (t / .62) ** 1.4) if t < .62 else ((250, 150, 96), (20, 30, 70), ((t - .62) / .38) ** .55)
        d.line([(0, y), (w, y)], fill=tuple(int(p + (q - p) * k) for p, q in zip(a, b)))
    for _ in range(70):
        x, y, r = dice.random() * w, dice.random() * h * .35, dice.choice([.6, .9, 1.3]) * s
        d.ellipse([x - r, y - r, x + r, y + r], fill=(255, 244, 220))
    sun, glow = w * .32, Image.new("RGB", (w, h))
    g = ImageDraw.Draw(glow)
    for r in range(int(170 * s), 0, -2):
        g.ellipse([sun - r, h * .6 - r, sun + r, h * .6 + r], fill=tuple(int(c * (1 - r / (170 * s)) ** 2) for c in (255, 170, 90)))
    glow.paste((0, 0, 0), [0, horizon, w, h])
    im = ImageChops.add(im, glow)
    d = ImageDraw.Draw(im)
    d.pieslice([sun - 44 * s, horizon - 44 * s, sun + 44 * s, horizon + 44 * s], 180, 360, fill=(255, 232, 170))
    for i in range(26):     # its road on the water
        y, half, x = horizon + 4 * s + i * i * .33 * s, (46 - i * 1.1) * s * (.6 + .4 * dice.random()), sun + dice.uniform(-8, 8) * s
        d.line([(x - half, y), (x + half, y)], fill=(255, 206, 140), width=max(1, int((1 + i * .12) * s)))
    for base, swell, color, phase in ((46, 22, (92, 52, 98), 1.2), (24, 14, (52, 34, 78), 3.4)):
        ridge = [(x, horizon - (base + swell * math.sin(x / w * 5 + phase) + swell * .5 * math.sin(x / w * 13 + phase * 2)) * s) for x in range(0, w + 8, 4)]
        d.polygon([(0, horizon), *ridge, (w, horizon)], fill=color)
    d.polygon([(w * x, h * y) for x, y in ((.62, .80), (.68, .66), (.76, .62), (.88, .63), (.97, .72), (1, .80), (1, 1), (.56, 1))], fill=(20, 16, 34))
    x, top, bottom = w * .8, h * .22, h * .64
    if turn is not None:
        lamp, beam = (x, top - 12 * s), Image.new("RGB", (w, h))
        b = ImageDraw.Draw(beam)
        for a in (turn, turn + math.pi):
            c = math.cos(a)
            end, spread = (lamp[0] + math.copysign(w * 1.1 * abs(c) + 6, c), lamp[1] + math.sin(a) * 30 * s), (26 + 50 * abs(c)) * s
            for k in range(12, 0, -1):
                b.polygon([lamp, (end[0], end[1] - spread * k / 12), (end[0], end[1] + spread * k / 12)], fill=tuple(int(v * (1 - k / 13) * .55) for v in (255, 240, 180)))
        im = ImageChops.add(im, beam.filter(ImageFilter.GaussianBlur(2 * s)))
        d = ImageDraw.Draw(im)

    def half(y):
        return (15 + (y - top) / (bottom - top) * 12) * s

    for i in range(5):
        y0, y1 = top + (bottom - top) * i / 5, top + (bottom - top) * (i + 1) / 5
        d.polygon([(x - half(y0), y0), (x + half(y0), y0), (x + half(y1), y1), (x - half(y1), y1)], fill=(236, 228, 220) if i % 2 else (206, 52, 58))
    for y in range(int(top), int(bottom)):      # the side away from the sun
        d.line([(x + half(y) * .35, y), (x + half(y), y)], fill=tuple(int(v * .68) for v in im.getpixel((int(x), y))))
    d.rectangle([x - 20 * s, top - 3 * s, x + 20 * s, top + 2 * s], fill=(30, 24, 44))
    d.rectangle([x - 11 * s, top - 22 * s, x + 11 * s, top - 3 * s], fill=(255, 240, 170))
    d.polygon([(x - 15 * s, top - 22 * s), (x + 15 * s, top - 22 * s), (x, top - 38 * s)], fill=(150, 34, 46))
    bx, by = w * .2, h * .80
    d.polygon([(bx - 44 * s, by), (bx + 48 * s, by), (bx + 34 * s, by + 16 * s), (bx - 32 * s, by + 16 * s)], fill=(24, 20, 40))
    d.line([(bx, by), (bx, by - 74 * s)], fill=(24, 20, 40), width=max(1, int(3 * s)))
    d.polygon([(bx + 4 * s, by - 72 * s), (bx + 4 * s, by - 6 * s), (bx + 40 * s, by - 6 * s)], fill=(244, 226, 206))
    d.polygon([(bx - 4 * s, by - 60 * s), (bx - 4 * s, by - 6 * s), (bx - 28 * s, by - 6 * s)], fill=(222, 190, 176))
    return im


def small(w, h, turn=None):
    return harbour(w * 3, h * 3, turn).resize((w, h), Image.LANCZOS)


# A stamp of 22 by 26 pixels: its edge has teeth, and what is between them is clear.
STAMP = """
......................
.wwwwwwwwwwwwwwwwwwww.
.wbbbbbbbbbbbbbbbbbbw.
.wbbbbbbbbbbbbbbbbbbw.
.wbbbbbbbbrrbbbbbbbbw.
.wbbbbbbbrrrrbbbbbbbw.
.wyyybbbbbyybbbbbyyyw.
.wbyyyyybbyybbyyyyybw.
.wbbbyyyyyyyyyyyybbbw.
.wbyyyyybbyybbyyyyybw.
.wyyybbbbkkkkbbbbyyyw.
.wbbbbbbbrrrrbbbbbbbw.
.wbbbbbbbrrrrbbbbbbbw.
.wbbbbbbbccccbbbbbbbw.
.wbbbbbbbccccbbbbbbbw.
.wbbbbbbrrrrrrbbbbbbw.
.wbbbbbbrrrrrrbbbbbbw.
.wbbbbbbccccccbbbbbbw.
.wbbbbbbcckkccbbbbbbw.
.wtttbbkkkkkkkkbbtttw.
.wtttttkkkkkkkkkttttw.
.wttcttttttttttttcttw.
.wtttttctttttcttttttw.
.wttttttttttttttttttw.
.wwwwwwwwwwwwwwwwwwww.
......................
""".split()


def stamp():
    inks = {"w": (244, 236, 220, 255), "b": (38, 44, 96, 255), "r": (214, 58, 62, 255), "y": (255, 224, 130, 255), "k": (24, 20, 40, 255),
            "c": (250, 240, 228, 255), "t": (34, 122, 132, 255)}
    im = Image.new("RGBA", (len(STAMP[0]), len(STAMP)))
    for y, line in enumerate(STAMP):
        for x, c in enumerate(line):
            edge = c == "." and (x + y) % 2 == 0 and 0 < x + y < len(STAMP[0]) + len(STAMP) - 2
            im.putpixel((x, y), inks["w"] if edge else inks.get(c, (0, 0, 0, 0)))
    return im


def film(w, h, count):
    """The turning lamp in 34 colors for all frames: those of the whole, and the tower's own, which are too few to be noticed."""
    frames = [small(w, h, i / count * math.pi) for i in range(count)]
    whole = Image.new("RGB", (w, h * count))
    for i, im in enumerate(frames):
        whole.paste(im, (0, h * i))
    tower = frames[0].crop((w * 7 // 10, h // 10, w * 9 // 10, h * 2 // 3))
    colors = whole.quantize(26, dither=Image.Dither.NONE).getpalette()[:78] + tower.quantize(8, method=Image.Quantize.MAXCOVERAGE, dither=Image.Dither.NONE).getpalette()[:24]
    palette = Image.new("P", (1, 1))
    palette.putpalette(colors)
    return [im.quantize(palette=palette, dither=Image.Dither.NONE) for im in frames]


def packed(im, kind, **how):
    out = io.BytesIO()
    im.save(out, kind, **how)
    return out.getvalue()


def pictures():
    """The files by name; a film is a list of them."""
    turns = [i / 12 * math.pi for i in range(12)]
    moving = film(96, 60, 8)
    return {
        "harbour.jpg": packed(small(480, 300), "JPEG", quality=80, optimize=True),
        "lighthouse.jpg": [packed(small(240, 150, t), "JPEG", quality=74, optimize=True) for t in turns],
        "harbour-small.jpg": packed(small(160, 100), "JPEG", quality=74, optimize=True),
        "lighthouse-small.gif": packed(moving[0], "GIF", save_all=True, append_images=moving[1:], duration=120, loop=0, optimize=True),
        "stamp.png": packed(stamp(), "PNG", optimize=True),
    }


def words(data):
    return base64.b64encode(data).decode()


def main(folder=None):
    files = pictures()
    if folder:
        os.makedirs(folder, exist_ok=True)
        for name, data in files.items():
            for i, one in enumerate(data if isinstance(data, list) else [data]):
                stem, end = os.path.splitext(name)
                with open(os.path.join(folder, f"{stem}-{i:02}{end}" if isinstance(data, list) else name), "wb") as f:
                    f.write(one)
                print(f"{len(one):7} {name} {i}")
        return
    path = os.path.join(ROOT, "apps", "exhibits", "postcard", "scene.json")
    with open(path, encoding="utf-8") as f:
        text = f.read()
    images = [{"op": "image", "id": "harbour", "base64": words(files["harbour.jpg"])},
              {"op": "image", "id": "lighthouse", "loops": 0, "frames": [{"base64": words(v), "durationUs": 100000} for v in files["lighthouse.jpg"]]},
              {"op": "image", "id": "stamp", "base64": words(files["stamp.png"])}]
    lines = [line for line in text.split("\n") if not line.lstrip().startswith('{"op": "image",')]
    at = next(i for i, line in enumerate(lines) if '"steps": [' in line) + 1
    lines[at:at] = ["  " + json.dumps(image) + "," for image in images]
    with open(path, "w", encoding="utf-8") as f:
        f.write("\n".join(lines))
    path = os.path.join(ROOT, "apps", "studio", "starters.json")
    with open(path, encoding="utf-8") as f:
        lines = f.read().split("\n")
    looks = {"Picture": "harbour-small.jpg", "Moving picture": "lighthouse-small.gif", "Pixel art": "stamp.png"}
    for i, line in enumerate(lines):
        for label, name in looks.items():
            if f'"label": "{label}"' in line and '"image-view"' in line:
                end = "," if line.rstrip().endswith(",") else ""
                starter = json.loads(line.rstrip().rstrip(","))
                starter["parts"][0]["base64"] = words(files[name])
                lines[i] = line[:len(line) - len(line.lstrip())] + json.dumps(starter, ensure_ascii=False) + end
                looks[label] = None
    assert not any(looks.values()), looks
    with open(path, "w", encoding="utf-8") as f:
        f.write("\n".join(lines))


if __name__ == "__main__":
    main(*sys.argv[1:])

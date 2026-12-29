#!/usr/bin/env python3
"""Is there an Argand scene beside egui's own panel in the picture that the example took of itself?

    picture.py FILE.png

A window can open, close and exit with 0 and have shown nothing. So this reads the picture: its size, and how many
colours stand in egui's panel on the left and in the scene on the right. No package is needed.
"""
import struct
import sys
import zlib

WIDTH, HEIGHT = 960, 540  # what src/main.rs asks for
SIDE = 210                # egui's panel, src/main.rs
EGUI, SCENE = 8, 40       # seen on 28 December 2026, with glow and with wgpu: 189 and 417


def read(data):
    """The width, the height and the rows of a PNG with eight bits for each of red, green, blue and alpha."""
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("not a PNG")
    at, head, packed, ended = 8, None, b"", False
    while at + 12 <= len(data) and not ended:
        size, kind = struct.unpack(">I4s", data[at:at + 8])
        body = data[at + 8:at + 8 + size]
        if kind == b"IHDR":
            head = struct.unpack(">IIBBBBB", body)
        elif kind == b"IDAT":
            packed += body
        ended = kind == b"IEND"
        at += 12 + size
    if head is None or not ended:
        raise ValueError("a PNG that breaks off")
    width, height = head[:2]
    if head[2:] != (8, 6, 0, 0, 0):
        raise ValueError("not eight bits of red, green, blue and alpha")
    try:
        raw = zlib.decompress(packed)
    except zlib.error as error:
        raise ValueError(f"its picture cannot be unpacked: {error}") from None
    line = width * 4
    if len(raw) != height * (line + 1):
        raise ValueError("rows are missing")
    rows, above = [], bytearray(line)
    for y in range(height):
        start = y * (line + 1)
        way, row = raw[start], bytearray(raw[start + 1:start + 1 + line])
        if way > 4:
            raise ValueError("a row with an unknown filter")
        for x in range(line if way else 0):
            left = row[x - 4] if x >= 4 else 0
            up, corner = above[x], above[x - 4] if x >= 4 else 0
            if way == 1:
                guess = left
            elif way == 2:
                guess = up
            elif way == 3:
                guess = (left + up) // 2
            else:
                near = [(abs(up - corner), 0, left), (abs(left - corner), 1, up), (abs(left + up - 2 * corner), 2, corner)]
                guess = min(near)[2]
            row[x] = (row[x] + guess) & 255
        rows.append(bytes(row))
        above = row
    return width, height, rows


def colours(rows, first, last):
    return len({row[x * 4:x * 4 + 3] for row in rows for x in range(first, last)})


def judge(data):
    """What is wrong with the picture, or None, and a line that says what was seen."""
    try:
        width, height, rows = read(data)
    except ValueError as error:
        return str(error), ""
    if (width, height) != (WIDTH, HEIGHT):
        return f"{width}x{height}, and the window is {WIDTH}x{HEIGHT}", ""
    # A little away from the edge between the two, which can be dragged.
    left, right = colours(rows, 0, SIDE - 20), colours(rows, SIDE + 40, width)
    seen = f"{width}x{height}, {left} colours in egui's panel, {right} in the scene"
    if left < EGUI:
        return "egui's panel is empty: " + seen, seen
    if right < SCENE:
        return "the scene is empty: " + seen, seen
    return None, seen


def main(words):
    if len(words) != 1:
        print(__doc__, file=sys.stderr)
        return 2
    try:
        with open(words[0], "rb") as file:
            data = file.read()
    except OSError as error:
        print(f"picture: {error}", file=sys.stderr)
        return 1
    wrong, seen = judge(data)
    if wrong:
        print(f"picture: {words[0]}: {wrong}", file=sys.stderr)
        return 1
    print(f"picture: {words[0]}: {seen}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

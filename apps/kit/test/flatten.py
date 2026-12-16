#!/usr/bin/env python3
"""A translucent panel over the matte, as the kit's frame dump writes it, is
the linear-light source-over docs/CONTRACTS.md gives the presenter, not the
encoded-sRGB blend. Usage: flatten.py PROGRAM"""
import subprocess
import sys
import tempfile
from pathlib import Path

program = sys.argv[1]
matte, fill = (20, 40, 200), (200, 100, 50, 128)


def to_linear(v):
    v /= 255
    return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4


def to_encoded(v):
    return round(255 * (12.92 * v if v <= 0.0031308 else 1.055 * v ** (1 / 2.4) - 0.055))


alpha = fill[3] / 255
linear = tuple(to_encoded(to_linear(m) * (1 - alpha) + to_linear(f) * alpha) for m, f in zip(matte, fill))
encoded = tuple((m * (255 - fill[3]) + f * fill[3] + 127) // 255 for m, f in zip(matte, fill))
assert linear != encoded, 'the case must tell the two blends apart'

with tempfile.TemporaryDirectory() as directory:
    dump = Path(directory, 'frame.cells')
    run = subprocess.run([program, '--size', '12x4', '--dump', str(dump)], capture_output=True, text=True, timeout=60)
    if run.returncode:
        sys.exit(f'{program} failed ({run.returncode}): {run.stderr}')
    cells = [line.split() for line in dump.read_text().splitlines()]

if len(cells) != 48:
    sys.exit(f'expected 48 cells, got {len(cells)}')


def rgb(value):
    value = int(value)
    return ((value >> 16) & 255, (value >> 8) & 255, value & 255)


def near(got, want):
    return all(abs(a - b) <= 1 for a, b in zip(got, want))


# What a white glyph at half opacity shows over the flattened panel, in linear light.
def over(below, above, alpha):
    return tuple(to_encoded(to_linear(b) * (1 - alpha) + to_linear(a) * alpha) for b, a in zip(below, above))


ghost = over(linear, (255, 255, 255), 128 / 255)
for x, y, scalar, fg, bg, lead in cells:
    x, y, scalar = int(x), int(y), int(scalar)
    where = f'cell {x},{y}'
    if not near(rgb(bg), linear):
        sys.exit(f'{where}: background {rgb(bg)}; linear light gives {linear}, encoded sRGB {encoded}')
    if (x, y) == (0, 0):
        # the foreground, flattened over the background beneath it
        if scalar != 65 or not near(rgb(fg), ghost):
            sys.exit(f'{where}: glyph {scalar} foreground {rgb(fg)}; linear light gives {ghost}')
    elif y >= 2 and not near(rgb(fg), linear):
        # the thumbnail's half-cells are the panel over the matte
        sys.exit(f'{where}: thumbnail half {rgb(fg)}; linear light gives {linear}, encoded sRGB {encoded}')
print(f'kit flatten ok: fill, foreground {ghost} and thumbnail at {linear} (encoded sRGB would be {encoded})')

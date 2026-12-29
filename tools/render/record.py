#!/usr/bin/env python3
"""Record an Argand application driven by a script into an animated WebP.

    record.py PROGRAM SIZE STEPS.txt OUT.webp [--every MS] [--cell WxH] [--quality Q] [-- program args]

STEPS.txt is an application script (wait, key, text, click ...). Every
`wait N` is split so that a frame is dumped each --every milliseconds.
"""
import os
import subprocess
import sys
import tempfile

from PIL import Image

args = sys.argv[1:]
extra = []
if '--' in args:
    cut = args.index('--')
    args, extra = args[:cut], args[cut + 1:]
program, size, steps, out = args[:4]
opts = dict(zip(args[4::2], args[5::2]))
every = int(opts.get('--every', 125))
cell = opts.get('--cell', '8x16')
quality = int(opts.get('--quality', 72))
render = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'cells2png.py')
if not os.path.exists(render):
    sys.exit("record: cells2png.py must be beside this script")

work = tempfile.mkdtemp(prefix='argand-record-')
lines, frames, owed = [], 0, 0
for line in open(steps):
    line = line.strip()
    if not line or line.startswith('#'):
        continue
    if line.startswith('wait '):
        left = int(line.split()[1])
        while left > 0:
            step = min(left, every - owed)
            lines.append(f'wait {step}')
            left -= step
            owed += step
            if owed >= every:
                lines.append(f'dump f{frames:04d}.cells')
                frames += 1
                owed = 0
    else:
        lines.append(line)
script = os.path.join(work, 'steps.txt')
open(script, 'w').write('\n'.join(lines) + '\n')
# A picture is for other people: no name of this machine, no journal and no log of it (ARGAND_KIT_ANONYMOUS).
done = subprocess.run([program, *extra, '--size', size, '--script', script], cwd=work, capture_output=True, text=True, timeout=600,
                      env=dict(os.environ, ARGAND_KIT_ANONYMOUS='1'))
if done.returncode:
    sys.exit(f'record: the program exited {done.returncode}: {done.stderr[-400:]}{done.stdout[-400:]}')
images = []
for i in range(frames):
    cells = os.path.join(work, f'f{i:04d}.cells')
    if not os.path.exists(cells):
        sys.exit(f'record: frame {i} was not dumped')
    png = cells[:-6] + '.png'
    subprocess.run([sys.executable, render, cells, png, '--cell', cell], check=True, capture_output=True)
    images.append(Image.open(png).convert('RGB'))
images[0].save(out, save_all=True, append_images=images[1:], duration=every, loop=0, quality=quality, method=6)
print(f'{out}: {frames} frames, {images[0].size[0]}x{images[0].size[1]}, {os.path.getsize(out) // 1024} KiB')

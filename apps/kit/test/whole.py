#!/usr/bin/env python3
"""No program leaves a node as it was when its paint has changed.

    whole.py PROBE FRONT GALLERY STUDIO PLAY

A paint invalidation names one node, and a publish may paint the named nodes
alone: a program that changes another node without naming it shows that one's
old cells. Each program here is driven through a script. At every stop the
frame it shows (dump) is compared with the same moment painted whole
(dump-whole): they must be the same file.

PROBE (whole_app.c) first shows that the comparison can fail: started with
--stale it names one of its two nodes, and the two dumps must differ."""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

probe, front, gallery, studio, play = map(os.path.abspath, sys.argv[1:6])

STEPS = {
    'front': (front, ['--size', '120x36'], ['wait 400', 'stop', 'move 60 18', 'wait 100', 'stop', 'key 2', 'wait 300', 'stop']),
    'hall': (gallery, ['--size', '120x36'], ['wait 400', 'stop', 'key right', 'wait 200', 'stop', 'move 60 18', 'stop']),
    'exhibit': (gallery, ['--size', '120x36', '--exhibit', 'signal', '--inside'], ['wait 400', 'stop', 'move 40 12', 'wait 100', 'stop']),
    'studio': (studio, ['--size', '170x50'], ['wait 400', 'stop', 'move 80 20', 'wait 100', 'stop', 'click 80 20', 'wait 200', 'stop']),
    'play': (play, ['signal', '--size', '120x36'], ['wait 400', 'stop', 'move 40 12', 'wait 100', 'stop']),
}


def run(directory, name, program, flags, steps):
    """The stops of one session, each as the rows of its two dumps."""
    work = Path(directory, name)
    work.mkdir()
    lines, stops = [], 0
    for step in steps:
        if step == 'stop':
            lines += [f'dump {stops}.cells', f'dump-whole {stops}.whole']
            stops += 1
        else:
            lines.append(step)
    Path(work, 'steps.txt').write_text('\n'.join(lines) + '\n')
    env = dict(os.environ, HOME=str(work), XDG_DATA_HOME=str(work / 'data'), LC_ALL='C', TZ='UTC',
               ARGAND_KIT_ANONYMOUS='1', TIDEWATCH_DEMO='1')
    done = subprocess.run([program, *flags, '--script', 'steps.txt'], cwd=work, env=env, capture_output=True, text=True)
    if done.returncode:
        sys.exit(f'{name}: exit {done.returncode}: {done.stderr}')
    pairs = [(Path(work, f'{i}.cells').read_text().splitlines(), Path(work, f'{i}.whole').read_text().splitlines())
             for i in range(stops)]
    if not all(shown and len(shown) == len(whole) for shown, whole in pairs):
        sys.exit(f'{name}: a dump is empty, or the two of a stop have different sizes')
    return pairs


def differing(pair):
    return [(a, b) for a, b in zip(*pair) if a != b]


with tempfile.TemporaryDirectory() as directory:
    named = run(directory, 'named', probe, [], ['wait 200', 'stop', 'wait 100', 'stop'])
    stale = run(directory, 'stale', probe, ['--stale'], ['wait 200', 'stop', 'wait 100', 'stop'])
    if any(map(differing, named)):
        sys.exit(f'the probe names both nodes and still differs: {differing(named[0])}')
    if [len(differing(pair)) for pair in stale] != [1, 1] or named[0][0] == named[1][0]:
        sys.exit(f'the comparison does not see a node that was not named: {[differing(p) for p in stale]}')
    stops = 0
    for name, (program, flags, steps) in STEPS.items():
        for at, pair in enumerate(run(directory, name, program, flags, steps)):
            bad = differing(pair)
            if bad:
                sys.exit(f'{name}, stop {at}: {len(bad)} cells are not what painting every node gives; the first, '
                         f'shown and whole: {bad[0]}')
            stops += 1
print(f'kit whole ok: {stops} frames of {len(STEPS)} sessions are what painting every node gives')

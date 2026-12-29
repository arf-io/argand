#!/usr/bin/env python3
"""A screen that hangs on the front page is played with Enter as soon as Tab is on it, also while the last of the way there is
still to go; before that Enter does nothing. Escape and going on end it. A browser scrolls the last of the way slowly and may
stop in it, so the page is also left standing there: a little before its place, and further back."""
import argparse
import os
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor

READY, PLAYED = 'Click to use. Esc leaves.', 'Keys and pointer go here. Esc to leave.'
FAILED = 'Click or press Enter to try again.'


def rows_of(path):
    """The letters of a dump, one text for each row."""
    with open(path) as f:
        cells = [tuple(int(value) for value in line.split()[:3]) for line in f]
    rows = [[' '] * (1 + max(x for x, _, _ in cells)) for _ in range(1 + max(y for _, y, _ in cells))]
    for x, y, scalar in cells:
        rows[y][x] = chr(scalar) if scalar else ' '
    return [''.join(row) for row in rows]


def run(program, lines, parts='ready'):
    """What the last lines of the script say, by the name of the file: the text of each picture, and each Tab's stop."""
    with tempfile.TemporaryDirectory(prefix='front-play-') as work:
        script = os.path.join(work, 'steps.txt')
        with open(script, 'w') as f:
            f.write('\n'.join(lines) + '\n')
        env = dict(os.environ, ARGAND_KIT_ANONYMOUS='1', HOME=work, FRONT_PARTS=parts)
        for name in ('ARGAND_TAB', 'ARGAND_FOCUS_MARK'):
            env.pop(name, None)
        done = subprocess.run([program, '--size', '160x50', '--script', script], cwd=work, env=env, capture_output=True, text=True, timeout=600)
        assert done.returncode == 0, f'the program left with {done.returncode}:\n{(done.stdout + done.stderr)[-2000:]}'
        out = {}
        for name in os.listdir(work):
            if name.endswith('.cells'):
                out[name] = '\n'.join(rows_of(os.path.join(work, name)))
            elif name.endswith('.stop'):
                with open(os.path.join(work, name)) as f:
                    out[name] = f.read()
        return out


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--program', required=True)
    program = os.path.abspath(parser.parse_args().program)
    start = ['wait 3000']

    # The first press of Tab that comes to a screen that can be played: the big one of its stop.
    there = run(program, start + [line for i in range(1, 60) for line in ('key tab', 'wait 1200', f'stop {i}.stop', f'dump {i}.cells')])
    presses = None
    for i in range(1, 60):
        words = there.get(f'{i}.stop', '').split()
        if words[:1] == ['stop'] and int(words[6]) > 40 and int(words[7]) > 12 and READY in there[f'{i}.cells']:
            presses = i
            break
    assert presses, 'Tab comes to no screen that can be played'
    way = start + ['key tab', 'wait 1200'] * (presses - 1) + ['key tab']

    def early(ms):
        return ms, run(program, way + ([f'wait {ms}'] if ms else []) + ['stop on.stop', 'key enter', 'wait 2500', 'dump played.cells'])

    failures, first = [], None
    with ThreadPoolExecutor(4) as pool:
        for ms, out in pool.map(early, range(0, 640, 20)):
            on = out['on.stop'].startswith('stop')
            first = ms if on and first is None else first
            if (PLAYED if on else READY) not in out['played.cells']:
                failures.append(f'{ms} ms after Tab, {"on it" if on else "still on the way"}: Enter {"does not play it" if on else "does something"}')
    if not first:
        failures.append(f'Tab was on it after {first} ms: that tests nothing')

    # Left standing on the last of the way: what Tab is on can be played, and stays so. Further back it is over.
    out = run(program, way + ['wait 1200', 'scroll -0.07', 'wait 1200', 'stop near.stop', 'key enter', 'wait 1200', 'dump near.cells',
                              'scroll -0.3', 'wait 1200', 'scroll +0.37', 'wait 1200', 'dump far.cells'])
    if not out['near.stop'].startswith('stop'):
        failures.append('Tab is on nothing a little before the place of the stop: that tests nothing')
    if PLAYED not in out['near.cells']:
        failures.append('a little before the place of its stop: Enter does not play it')
    if READY not in out['far.cells']:
        failures.append('not so: going back a part of the way ends it')

    out = run(program, way + ['wait 1200', 'key enter', 'wait 600', 'dump played.cells', 'key escape', 'wait 600', 'dump left.cells',
                              'key enter', 'wait 600', 'dump again.cells', 'key down', 'wait 2500', 'key up', 'wait 2500', 'dump back.cells'])
    for name, text, what in (('played', PLAYED, 'Enter plays it'), ('left', READY, 'Escape leaves it'),
                             ('again', PLAYED, 'Enter plays it once more'), ('back', READY, 'going on ends it')):
        if text not in out[f'{name}.cells']:
            failures.append(f'not so: {what}')
    # A program that did not come: Tab goes from the screen to "Try again", which lies on it, and Enter there does it.
    out = run(program, way + ['wait 1200', 'dump failed.cells'] + [line for i in range(1, 4) for line in ('key tab', 'wait 1200', f'stop {i}.stop')],
              parts='failed')
    if FAILED not in out['failed.cells'] or 'Try again' not in out['failed.cells']:
        failures.append('not so: a program that did not come says so')
    stops = [out[f'{i}.stop'].split() for i in range(1, 4)]
    again = next((i for i, words in enumerate(stops, 1) if words[:1] == ['stop'] and int(words[6]) == len('Try again') + 4), None)
    if again:
        out = run(program, way + ['wait 1200'] + ['key tab', 'wait 1200'] * again + ['key enter', 'wait 1200', 'dump tried.cells'], parts='failed')
        if READY not in out['tried.cells'] or FAILED in out['tried.cells']:
            failures.append('not so: Enter on "Try again" tries it again')
    else:
        failures.append(f'Tab does not go on to "Try again": {stops}')

    for failure in failures:
        print(f'FAIL {failure}')
    if failures:
        raise SystemExit(1)
    print(f'played after {presses} presses of Tab, from {first} ms on')


if __name__ == '__main__':
    main()

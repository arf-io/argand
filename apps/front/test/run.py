#!/usr/bin/env python3
"""The opening picture, run without a terminal: two Featured exhibits hang in it, drawn by lot, and change places
with the others one at a time; --show names the ones to hang instead."""
import argparse
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))


def run(front, size, seconds, *more):
    with tempfile.TemporaryDirectory(prefix='front-') as work:
        dump = os.path.join(work, 'front.cells')
        env = dict(os.environ, ARGAND_KIT_TRACE='1', ARGAND_KIT_ANONYMOUS='1', HOME=work)
        done = subprocess.run([front, *more, '--size', size, '--seconds', str(seconds), '--dump', dump],
                              cwd=work, env=env, capture_output=True, text=True, timeout=600)
        said = done.stdout + done.stderr
        assert done.returncode == 0, f'the program left with {done.returncode}:\n{said}'
        assert os.path.getsize(dump) > 0, 'nothing was drawn'
        assert not [line for line in said.splitlines() if line.startswith('exhibit ')], f'a scene refused a command:\n{said}'
        shown = [(int(p), name, float(at)) for p, name, at in re.findall(r'^front: pane (\d) shows (\w+) at ([\d.]+) s$', said, re.M)]
        count = re.search(r'^front: (\d+) exhibits to show$', said, re.M)
        assert count, f'the program does not say what it can show:\n{said}'
        return shown, int(count.group(1))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--front', required=True)
    front = os.path.abspath(parser.parse_args().front)
    with open(os.path.join(HERE, '..', '..', 'exhibits', 'ORDER')) as f:
        order = [line.strip() for line in f if re.fullmatch(r'[a-z][a-z0-9_]*', line.strip())]

    # Every exhibit of ours is Featured; two hang at once, and after a while another takes the place of one.
    shown, count = run(front, '160x56', 32)
    assert count == len(order), f'{count} of {len(order)} exhibits are Featured'
    assert [p for p, _, at in shown if at == 0] == [1, 2], f'not two exhibits at the start: {shown}'
    assert all(name in order for _, name, _ in shown), f'not our exhibits: {shown}'
    assert len(shown) > 2, f'nothing changed in 32 seconds: {shown}'
    wall = {}
    for pane, name, at in shown:
        assert name not in wall.values(), f'{name} hangs twice at {at} s: {shown}'
        wall[pane] = name

    # A window too narrow for two whole screens shows one, and one too short for any shows none and still opens.
    run(front, '100x44', 2)
    run(front, '60x20', 2)

    # No window is too small to stay open, and one that shrinks to nothing and grows again shows the picture.
    for size in ('1x1', '2x2', '9x3'):
        run(front, size, 1)
    with tempfile.TemporaryDirectory(prefix='front-') as work:
        steps = os.path.join(work, 'steps.txt')
        with open(steps, 'w') as f:
            f.write('wait 500\nsize 1 1\nwait 200\nsize 120 40\nwait 500\n')
        done = subprocess.run([front, '--size', '120x40', '--script', steps], cwd=work, env=dict(os.environ, ARGAND_KIT_ANONYMOUS='1', HOME=work),
                              capture_output=True, text=True, timeout=600)
        assert done.returncode == 0, f'a window made tiny ended the program:\n{done.stdout}{done.stderr}'

    # --help says what there is; what there is not is refused.
    for words, status, said in (['--help'], 0, '--show'), (['--shwo', 'radio'], 2, 'no option --shwo'), (['--show'], 2, 'needs a value'), (['radio'], 2, 'nothing takes radio'):
        done = subprocess.run([front, *words], capture_output=True, text=True, timeout=60)
        assert done.returncode == status and said in done.stdout + done.stderr, f'{words}: {done.returncode}: {done.stdout}{done.stderr}'

    # The ones asked for, and no others.
    shown, count = run(front, '160x56', 32, '--show', 'departures,radio')
    assert count == 2 and [name for _, name, _ in shown] == ['departures', 'radio'], f'not what was asked for: {shown}'
    print('front: ok')


if __name__ == '__main__':
    try:
        main()
    except AssertionError as problem:
        print(f'front: FAILED: {problem}')
        sys.exit(1)

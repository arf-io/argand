#!/usr/bin/env python3
"""Tab through everything that can be clicked in a program, run without a terminal.

    tab_walk.py --program PATH [--name NAME] --size 120x36 [--setup LINES] [--steps N] [--settle MS] [--enter all|N|none]
                [--twice ID,ID] [--least N] [--shows WORDS] [--follows SECTION]
                [-- the program's own arguments]

What can be clicked is what the program lists for the pointer (the script step "clickables"), and which of it a click can
reach is worked out here, from the cells, and not by the library. Tab has to reach each of these once, in the order of
reading, and come round to the first; Shift+Tab goes the same way back. Enter on each has to leave the picture, and what was
opened and copied, that a click there leaves. Exits 1 with the reasons."""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor

PARSER = argparse.ArgumentParser()
PARSER.add_argument('--program', required=True)
PARSER.add_argument('--size', default='120x36')
PARSER.add_argument('--setup', default='wait 1500', help='script steps, with ; or , between them')
PARSER.add_argument('--steps', type=int, default=80, help='more than there are things to click')
PARSER.add_argument('--settle', type=int, default=300, help='ms after each Tab')
PARSER.add_argument('--enter', default='all')
PARSER.add_argument('--twice', default='', help='ids that Enter may act on as a second click does, where the first one only chooses')
PARSER.add_argument('--passed', default='', help='nodes of the piece within that a press comes to and does nothing on')
PARSER.add_argument('--least', type=int, default=2, help='fewer things to click than this is a failure')
PARSER.add_argument('--sheet', action='store_true', help='a sheet keeps the keys: what lies below it, in other components, is out of reach')
PARSER.add_argument('--open', default='', help='a file to start the program with: each run has a copy of its own')
PARSER.add_argument('--shows', default='', help='words that are in the picture once the setup is done, blanks aside: it is there, and not another')
PARSER.add_argument('--follows', type=int, help='a section that tells of what has the focus, and is another where Tab has been elsewhere: all of it, as it is then')
PARSER.add_argument('--trace', action='store_true')
PARSER.add_argument('arguments', nargs='*')
OPTIONS = PARSER.parse_args()
WIDTH, HEIGHT = map(int, OPTIONS.size.split('x'))
SETUP = [step.strip() for step in re.split('[;,]', OPTIONS.setup) if step.strip()]
PASSED = {int(i) for i in OPTIONS.passed.split(',') if i}
TWICE = {int(i) for i in OPTIONS.twice.split(',') if i}
failures = []


def expect(condition, message):
    if not condition:
        failures.append(message)
        print(f'FAIL {message}')
    return condition


def run(lines, files, place):
    """The script, in a home of its own. What it said, and each of its files as text. Runs that are compared have the same
    place, since some programs show where they keep things."""
    work = os.path.join(place, 'home')
    os.mkdir(work)
    try:
        script = os.path.join(work, 'steps.txt')
        opened = [shutil.copy(OPTIONS.open, work)] if OPTIONS.open else []
        with open(script, 'w') as f:
            f.write('\n'.join(lines) + '\n')
        env = dict(os.environ, ARGAND_KIT_TRACE='1', ARGAND_KIT_ANONYMOUS='1', HOME=work, XDG_DATA_HOME=os.path.join(work, 'data'))
        for name in ('ARGAND_TAB', 'ARGAND_FOCUS_MARK'):
            env.pop(name, None)
        done = subprocess.run([os.path.abspath(OPTIONS.program), *OPTIONS.arguments, *opened, '--size', OPTIONS.size, '--script', script],
                              cwd=work, env=env, capture_output=True, text=True, timeout=900)
        said = done.stdout + done.stderr
        assert done.returncode == 0, f'the program left with {done.returncode}:\n{said[-2000:]}'
        out = {}
        for name in files:
            path = os.path.join(work, name)
            out[name] = b''             # a click that ends the program leaves no picture
            if os.path.exists(path):
                with open(path, 'rb') as f:
                    out[name] = f.read()
        return [line for line in said.splitlines() if re.match(r'(open|copy) ', line)], out
    finally:
        shutil.rmtree(work)


def clickables(text):
    """[key, (x, y, w, h), an open cell]: the key is (section, id, data), or "inner node N" for a component of the piece within.
    What is said later lies on top, and a dialog that keeps the keys leaves nothing below it to be reached."""
    things, found = [], []
    if OPTIONS.sheet:
        text = text[text.rindex('list '):]
    for line in text.splitlines():
        words = line.split()
        if words[0] == 'alone':
            things = []
        elif words[0] in ('click', 'area'):
            number = list(map(int, words[1:]))
            things.append((words[0], (number[2], number[0], number[1]), tuple(number[3:7])))
        elif words[0] == 'node' and int(words[1]) not in PASSED:
            x, y = int(words[3]), int(words[4])
            found.append((f'inner node {words[1]}', (x, y, 1, 1), (x, y)))
        elif words[0] == 'stop':
            x, y = int(words[11]), int(words[12])
            found.append((' '.join(['inner', *words[:10]]), (x, y, 1, 1), (x, y)))
    owner, cells = {}, {}
    for i, (_, _, (x, y, w, h)) in enumerate(things):
        for row in range(max(0, y), min(HEIGHT, y + h)):
            for column in range(max(0, x), min(WIDTH, x + w)):
                owner[column, row] = i
    for cell, i in owner.items():
        cells.setdefault(i, []).append(cell)
    for i, (kind, key, bounds) in enumerate(things):
        if kind == 'click' and i in cells:
            middle = (bounds[0] + bounds[2] // 2, bounds[1] + bounds[3] // 2)
            found.append((key, bounds, min(cells[i], key=lambda c: (abs(c[1] - middle[1]), abs(c[0] - middle[0])))))
    return found


def apart(one, other):
    """How many cells two runs differ in; all of them when they said something else."""
    if one[0] != other[0]:
        return WIDTH * HEIGHT
    a, b = one[1]['out.cells'].splitlines(), other[1]['out.cells'].splitlines()
    return sum(x != y for x, y in zip(a, b)) if len(a) == len(b) else WIDTH * HEIGHT


def places(one, other):
    """Where two pictures differ, for whoever has to find out why."""
    a, b = one[1]['out.cells'].splitlines(), other[1]['out.cells'].splitlines()
    return [f'line {i + 1}: {x[:80]!r} and {y[:80]!r}' for i, (x, y) in enumerate(zip(a, b)) if x != y][:6] or 'one of them has no picture'


def walk(back, steps):
    """What has the focus after each Tab: (section, id, data) or a node, its bounds, and what could be clicked then."""
    lines, files = list(SETUP), ['stops']
    for i in range(steps):
        lines += [f'key tab{" shift" if back else ""}', f'wait {OPTIONS.settle}', 'stop stops', f'clickables c{i}']
        files.append(f'c{i}')
    with tempfile.TemporaryDirectory(prefix='tab-') as place:
        _, out = run(lines, files, place)
    seen = []
    for i, line in enumerate(out['stops'].decode().splitlines()):
        key, bounds = reached(line)
        assert bounds or line.split()[0] == 'inner' or line == 'none', line
        seen.append((key, bounds, clickables(out[f'c{i}'].decode())))
    return seen


def words_shown():
    """The lines of the picture the walk begins with, without their blanks."""
    with tempfile.TemporaryDirectory(prefix='tab-') as place:
        _, out = run([*SETUP, 'dump out.cells'], ['out.cells'], place)
    lines = {}
    for cell in out['out.cells'].decode().splitlines():
        number = cell.split()
        lines.setdefault(int(number[1]), []).append(chr(int(number[2]) or 32))
    return [''.join(letters).replace(' ', '') for letters in lines.values()]


def reached(line):
    """Which thing a line of the step "stop" names, as walk() does."""
    words = line.split()
    if words[0] == 'stop':
        number = list(map(int, words[1:8]))
        return (number[2], number[0], number[1]), tuple(number[3:7])
    if 'node' in words:
        at = words.index('node')
        return ' '.join(words[:at + 2]), tuple(map(int, words[at + 2:at + 6]))
    return line, None


def followed(key):
    return OPTIONS.follows is not None and not isinstance(key, str) and key[0] == OPTIONS.follows


def steady(keys):
    """The way without the section that is another each time."""
    return [key for key in keys if not followed(key)]


def expect_line_whole(seen, back):
    """Each time Tab gets to the section that follows the focus, it goes through all that is there then, in order."""
    i, times = 0, 0
    while i < len(seen):
        start = i
        while i < len(seen) and followed(seen[i][0]):
            i += 1
        if i == start:
            i += 1
        elif i < len(seen):         # else the walk ended in the middle of it
            shown = {}
            for key, bounds, _ in seen[start][2]:
                if followed(key):
                    shown[key] = min(shown.get(key, bounds), bounds, key=lambda r: (r[1], r[0]))
            want = sorted(shown, key=lambda key: (shown[key][1], shown[key][0]), reverse=back)
            went = [key for key, _, _ in seen[start:i]]
            expect(went == want, f'{"Shift+" if back else ""}Tab goes through {went} of the line that follows it, and {want} are there')
            times += 1
    expect(times, 'Tab never went through the line that follows it')


def turned(keys, backwards):
    """Shift+Tab goes the same way back."""
    expect(sorted(map(str, backwards)) == sorted(map(str, keys)), f'Shift+Tab misses {set(map(str, keys)) - set(map(str, backwards))}')
    # Where it begins is up to what had the focus.
    at = keys[::-1].index(backwards[0]) if backwards[0] in keys else 0
    want = keys[::-1][at:] + keys[::-1][:at]
    expect(backwards == want, f'Shift+Tab goes another way:\n  {backwards}\n  {want}')


def main():
    if OPTIONS.shows and not expect(any(OPTIONS.shows.replace(' ', '') in line for line in words_shown()), f'"{OPTIONS.shows}" is not there to walk through'):
        return
    seen = walk(False, OPTIONS.steps)
    if OPTIONS.trace:
        for i, (key, bounds, _) in enumerate(seen):
            print(i + 1, key, bounds)
    if not any(where for _, _, where in seen):
        expect(OPTIONS.least == 0, 'there is nothing to click')
        print('there is nothing to click, and Tab goes to nothing')
        return
    first = seen[0][0]
    turn = next((i for i in range(1, len(seen)) if seen[i][0] == first), None)
    if not expect(turn, f'{OPTIONS.steps} times Tab, and it is not back at the first, {first}: {[key for key, _, _ in seen]}'):
        return
    keys = [key for key, _, _ in seen[:turn]]
    print(f'Tab goes through {turn} things')
    expect(turn >= OPTIONS.least, f'only {turn} things: {keys}')
    expect('none' not in keys, f'a Tab leads to nothing: {keys}')
    expect(len(set(keys)) == len(keys), f'reached more than once: {sorted({str(k) for k in keys if keys.count(k) > 1})}')
    again = steady(key for key, _, _ in seen[turn:2 * turn])
    expect(again == steady(keys)[:len(again)], f'the second time round is another way: {again} after {keys}')

    # Everything a click could reach, at any step of the way.
    missed = {key: bounds for _, _, where in seen[:turn] for key, bounds, _ in where if key not in keys and not followed(key)}
    expect(not missed, f'never reached: {missed}')
    # As one reads: down, and along each row. A round that is all one section may begin in its middle, at what was chosen, and
    # goes back up once.
    ups = 1 if len({key[0] for key in keys if not isinstance(key, str)}) == 1 else 0
    for i in range(1, turn + 1):
        (a, _, _), (b, _, where) = seen[i - 1], seen[i % turn]
        if isinstance(a, str) or isinstance(b, str) or a[0] != b[0]:
            continue
        at = {}                 # a thing in two parts is where the first of them is
        for key, bounds, _ in where:
            at[key] = min(at.get(key, bounds), bounds, key=lambda r: (r[1], r[0]))
        if a in at and b in at and (at[a][1], at[a][0]) >= (at[b][1], at[b][0]):
            ups -= 1
            expect(ups >= 0, f'{b} at {at[b]} comes after {a} at {at[a]}')

    if OPTIONS.follows is not None:
        expect_line_whole(seen, False)
        most = max(sum(followed(key) for key, _, _ in where) for _, _, where in seen)
        returned = walk(True, turn + 2 * most + 1)
        expect_line_whole(returned, True)
        backwards = [key for key, _, _ in returned]
        way, want = steady(backwards)[:len(steady(keys))], steady(keys)[::-1]
        at = want.index(way[0]) if way[0] in want else 0
        expect(way == want[at:] + want[:at], f'Shift+Tab goes another way:\n  {way}\n  {want[at:] + want[:at]}')
    else:
        backwards = [key for key, _, _ in walk(True, turn)]
        turned(keys, backwards)

    if OPTIONS.enter == 'none':
        return
    chosen = list(range(turn))
    if OPTIONS.enter != 'all':
        most = int(OPTIONS.enter)
        chosen = [chosen[i * len(chosen) // most] for i in range(most)] if most < len(chosen) else chosen
    done = ['focus-mark none', f'move {WIDTH - 1} {HEIGHT - 1}', 'wait 1500', 'dump out.cells']

    def compare(i):
        """(key, what is wrong or None, whether a click there does anything)"""
        with tempfile.TemporaryDirectory(prefix='tab-') as place:
            return compare_in(place, i)

    def compare_in(place, i):
        key = seen[i][0]
        # The short way round, first as fast as somebody in a hurry, and where that leads elsewhere with time after each.
        ways = [(i + 1, 'key tab')] + ([(backwards.index(key) + 1, 'key tab shift')] if key in backwards else [])
        count, tab = min(ways)
        for pace in (min(50, OPTIONS.settle), OPTIONS.settle):
            there = SETUP + [tab, f'wait {pace}'] * count + [f'wait {OPTIONS.settle}']
            _, out = run(there + ['stop stops', 'clickables where'], ['stops', 'where'], place)
            now, bounds = reached(out['stops'].decode().strip())
            if now == key:
                break
        else:
            return key, f'{count} times {tab} leads to {now}, not to {key}', False
        where = clickables(out['where'].decode())
        cell = next((cell for one, at, cell in where if one == key and at == bounds), None) or next((cell for one, _, cell in where if one == key), None)
        if not cell:
            return key, f'{key} at {bounds} has the focus, and no click reaches it', False
        point = f'move {cell[0]} {cell[1]}'

        def leaves(*lines):
            """What it said and showed."""
            return run(there + list(lines) + done, ['out.cells'], place)

        # The pointer has light and a sky that turns with it in some programs: there it stands on the same cell for both.
        idle, hover = leaves('wait 30', 'wait 100'), leaves(point, 'wait 100')
        before = 'wait 30' if idle == hover else point
        press = f'click {cell[0]} {cell[1]}'
        click = leaves(before, press)
        # A list acts when the button goes down, a button when it is let go, 50 ms later, and a picture that moves shows it.
        entered = []
        for keys in (('key enter', 'wait 50'), ('wait 50', 'key enter')):
            entered.append(leaves(before, *keys))
            if entered[-1] == click:
                return key, None, click != hover
        # Where a click a moment later leaves other sparks too, that many cells may differ, if the click itself changes far more.
        late = leaves(before, 'wait 50', press)
        sparks = apart(late, leaves(before, press, 'wait 50'))
        if sparks and 4 * sparks < apart(click, hover) and min(apart(one, click) for one in entered) <= sparks:
            return key, None, True
        # Where a click does nothing, Enter may do nothing too: no more than a moment later would change.
        if click == hover and min(apart(one, click) for one in entered) <= sparks:
            return key, None, False
        if key[1] in TWICE:         # where one click chooses and the second does
            twice = leaves(before, press, press)
            if leaves(before, 'wait 100', 'key enter', 'wait 50') == twice or leaves(before, 'key enter', 'wait 150') == twice:
                return key, None, twice != hover
        said = leaves(before, 'key enter', 'wait 50')[0]
        time.sleep(1.1)
        if said == click[0] and leaves(before, press) != click:
            return key, None, None              # two clicks leave two pictures: it shows the time of day
        what = f'says {said}, a click {click[0]}' if said != click[0] else f'leaves another picture than a click at {cell}: {places(entered[0], click)}'
        return key, f'Enter on {key} at {bounds} {what}', click != hover

    with ThreadPoolExecutor(max_workers=min(4, os.cpu_count() or 1)) as pool:
        results = list(pool.map(compare, chosen))
    for _, problem, _ in results:
        expect(not problem, problem)
    acts = sum(1 for _, _, does in results if does)
    quiet = [key for key, _, does in results if does is False]
    clocks = [key for key, _, does in results if does is None]
    print(f'Enter does what a click does on {sum(1 for _, p, _ in results if not p)} of {len(results)}; {acts} of them change something' + (f', not {quiet}' if quiet else '') +
          (f'; the time of day is in what {clocks} show, so only what they said was compared' if clocks else ''))
    expect(acts > 0, 'no click changes anything, so nothing was compared')


main()
if failures:
    print(f'{len(failures)} failed')
    sys.exit(1)
print('ok')

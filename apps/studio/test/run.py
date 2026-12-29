#!/usr/bin/env python3
"""Drive Argand Stage with a scripted session and check what it left behind.

    run.py --studio BIN --source DIR --test NAME [--work DIR] [--keep]

A test is DIR/NAME.script (the kit's --script steps). Its first lines may
say `# size CxR` and `# args ...`. Argand Stage runs in a fresh directory
with HOME and XDG_DATA_HOME inside it, so nothing reaches the real home.
Then the check named NAME below reads the saved project, the frame dumps
and anything else the session wrote, and fails with a reason.
"""
import argparse
import base64
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unicodedata

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..', '..', 'tests', 'consumer'))
import pictures_terminal  # noqa: E402
STUDIO, ENV, PREFIX = None, None, None
PLAY = None             # argand-play, for the documentation's programs (--play)
SANITIZED = False       # Argand Stage under test is built with the sanitizers (--sanitized)


class Failure(Exception):
    pass


def patient(seconds):
    """A time limit chosen for a free machine, stretched by how overcommitted this one is now: load over
    processors, at least 1 and at most 10 (the same rule as tools/gallery/chrome.mjs). On a runner with 142
    ready to run on 32 processors, Argand Stage's check of every choice ran past its 600 seconds with nothing
    wrong in it. Limits only, never a measurement. Where the load cannot be read, the limit is as written."""
    try:
        return seconds * min(max(os.getloadavg()[0] / (os.cpu_count() or 1), 1), 10)
    except (AttributeError, OSError):
        return seconds


def expect(condition, message):
    if not condition:
        raise Failure(message)


# The first save of a screen opens the Save sheet: Enter keeps the name it has and decides nothing about the Gallery.
FIRST_SAVE = ['key s ctrl', 'wait 200', 'key enter', 'wait 200']


# ---- reading what the session left -----------------------------------------

def cells(path):
    """A dump as {(x, y): (scalar, fg, bg)}."""
    out = {}
    with open(path) as f:
        for line in f:
            p = line.split()
            if len(p) >= 5:
                out[(int(p[0]), int(p[1]))] = (int(p[2]), int(p[3]), int(p[4]))
    return out


def size(grid):
    return (max(x for x, _ in grid) + 1, max(y for _, y in grid) + 1)


def faint(cell):
    """The sky behind Argand Stage: half blocks of two colours next to each other. The upper ones are only ever a picture's."""
    scalar, a, b = cell
    return scalar == 0x2580 or scalar == 0x258c and all(abs((a >> s & 255) - (b >> s & 255)) < 8 for s in (0, 8, 16))


def speck(c):
    """Whether a character is a part of a cell, as the stars of the sky behind the words are: dots, octants, wedges, sextants."""
    c = ord(c)
    return 0x2800 <= c <= 0x28ff or 0x1cd00 <= c <= 0x1cfff or 0x1fb00 <= c <= 0x1fbff or 0x2596 <= c <= 0x259f or 0x25e2 <= c <= 0x25e5


def text(grid, y, x0=0, x1=None):
    w, _ = size(grid)
    x1 = w if x1 is None else x1
    return ''.join(' ' if faint(grid.get((x, y), (32, 0, 0))) else chr(grid.get((x, y), (32,))[0]) for x in range(x0, x1))


def screen(grid):
    _, h = size(grid)
    return '\n'.join(text(grid, y) for y in range(h))


def contrast(a, b):
    """The contrast of two 0xrrggbb colours as WCAG 2 counts it, 1 to 21."""
    def light(c):
        v = [((c >> shift) & 255) / 255 for shift in (16, 8, 0)]
        r, g, b_ = (x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4 for x in v)
        return 0.2126 * r + 0.7152 * g + 0.0722 * b_ + 0.05
    la, lb = light(a), light(b)
    return max(la, lb) / min(la, lb)


def hard_to_read(grid, least=4.5):
    """The letters and digits that stand at less than this to 1 on what is behind them: [(x, y, letter, contrast)]."""
    return [(x, y, chr(c), round(contrast(fg, bg), 2)) for (x, y), (c, fg, bg) in sorted(grid.items(), key=lambda i: (i[0][1], i[0][0]))
            if chr(c).isalnum() and contrast(fg, bg) < least]


def canvas_origin(grid):
    """Where design cell (0, 0) is drawn: inside the corner of the canvas frame, right of the bar."""
    w, h = size(grid)
    for y in range(2, min(h, 20)):
        for x in range(30, w - 1):
            if grid.get((x, y), (0,))[0] == 0x256d and grid.get((x + 1, y), (0,))[0] in (0x252c, 0x2500):
                return x + 1, y + 1
    raise Failure('no canvas in the frame')


def unspaced(s):
    """Letter-spaced capitals read as words: 'S H E L F' -> 'SHELF', and a star of the sky between two of them is not read."""
    return ''.join(c for c in s if c != ' ' and not speck(c))


def library(work):
    return os.path.join(work, 'data', 'argand', 'studio', 'screens')


def project(work, name='untitled.argand.json'):
    """A saved screen: in the library (where Ctrl+S saves), or beside the session."""
    path = os.path.join(library(work), name)
    if not os.path.exists(path):
        path = os.path.join(work, name)
    expect(os.path.exists(path), f'{name} was not saved')
    with open(path) as f:
        return json.load(f)


def element(doc, ident):
    for e in doc['elements']:
        if e['id'] == ident:
            return e
    raise Failure(f'no element {ident} in the saved project')


# ---- the checks ------------------------------------------------------------

def check_select_cover(work, out):
    doc = project(work)
    label, panel = element(doc, 'label1'), element(doc, 'panel1')
    # The panel was placed over the label; a second click reached the label and the drag moved it.
    expect((panel['x'], panel['y']) == (33, 10), f'the panel moved: {panel["x"]},{panel["y"]}')
    expect((label['x'], label['y']) != (39, 14), 'the covered label was not moved')
    expect(label['x'] < 39 and label['y'] < 14, f'the label moved the wrong way: {label["x"]},{label["y"]}')
    # Then Shift+arrows resized it.
    expect((label['width'], label['height']) == (21, 2), f'shift+arrows did not resize: {label["width"]}x{label["height"]}')
    # Handles: the panel's bottom-right handle pulled out by 6 by 2.
    expect((panel['width'], panel['height']) == (36, 10), f'the handle drag gave {panel["width"]}x{panel["height"]}, not 36x10')


def check_keyed_select(work, out):
    grid = cells(os.path.join(work, 'keyed.cells'))
    desk = screen(grid)
    # The configurator in the bar names the selection under its tabs.
    expect('label1' in text(grid, 6, 0, 56), 'a click where the keyed label is drawn did not select it:\n' + text(grid, 6, 0, 56))
    doc = project(work)
    keys = element(doc, 'label1').get('motion', {}).get('x', {}).get('track', {}).get('keys', [])
    at = {k.get('atUs', 0): k['value'] for k in keys}
    expect(at.get(0) == 39, f'the first key is not x 39 at 0 s: {keys}')
    # Left by 10 from 70; the drag may snap a cell onto a guide.
    expect(at.get(1000000) is not None and 58 <= at[1000000] <= 62, f'dragging the keyed label did not key x near 60 at 1 s: {keys}')
    del desk


def check_big_screen(work, out):
    doc = project(work)
    expect(doc['viewport'] == {'columns': 400, 'rows': 120}, f'viewport is {doc["viewport"]}')
    label = element(doc, 'label1')
    # Placed at the centre of what was showing after panning, far from the top-left corner.
    expect(label['x'] > 100 and label['y'] > 30, f'the label was not placed at the panned centre: {label["x"]},{label["y"]}')
    grid = cells(os.path.join(work, 'big1.cells'))
    s = screen(grid)
    expect('showing columns' in s and 'of 400' in s and 'of 120' in s, 'no indication of the visible part')
    expect('A quiet line' in s, 'the placed label is not drawn in the view')


def check_layout(work, out):
    for name in ('80x24', '120x36', '166x50', '240x70'):
        grid = cells(os.path.join(work, f'layout-{name}.cells'))
        w, h = size(grid)
        expect(f'{w}x{h}' == name, f'dump is {w}x{h}, not {name}')
        s = screen(grid)
        flat = unspaced(s)
        for word in ('ARGAND', 'BUILD', 'DETAILS'):
            expect(word in flat, f'{name}: {word} is missing')
        # The placed label is selected: the bar configures it, with what each option does.
        for word in ('A quiet line', 'pause', 'save', 'label1', 'The column of the piece'):
            expect(word in s, f'{name}: "{word}" is missing')
        # The tabs keep their words whatever is chosen; the first line of the details says what that is.
        tabs = next(y for y in range(h) if 'BUILD' in text(grid, y))
        expect(re.match(r' +BUILD +DETAILS ', text(grid, tabs)) and re.match(r'\W*label1\W+label\W', text(grid, tabs + 2)), f'{name}: the details do not say what they are of')
        # With nothing open over the screen, every word on it can be read.
        faint = hard_to_read(grid)
        expect(not faint, f'{name}: {len(faint)} letters stand at less than 4.5 to 1 on what is behind them: {faint[:12]}')


def starters(source):
    with open(os.path.join(source, '..', 'starters.json')) as f:
        return json.load(f)


def shelf_first(items, query):
    """The starter the shelf's filter puts first, as Argand Stage matches it."""
    q = query.lower()
    for i, st in enumerate(items):
        if any(q in (st.get(k) or '').lower() for k in ('label', 'op', 'group', 'hint')):
            return i
    return -1


def every_kind_plan(source):
    """For each starter: how to find it on the shelf, its id, and where it should end up."""
    items = starters(source)
    plan, counts = [], {}
    for i, st in enumerate(items):
        phrase = next(q for q in (st['label'], st['hint'].rstrip('.'), st['hint']) if shelf_first(items, q) == i)
        # Stop typing once Enter will select this starter. Each keystroke draws the whole scene.
        query = next(phrase[:n] for n in range(1, len(phrase) + 1) if shelf_first(items, phrase[:n]) == i)
        stem = st['op'].replace('-', '')
        counts[stem] = counts.get(stem, 0) + 1
        w, h = min(st['width'], 96), min(st['height'], 28)
        x0, y0 = max(0, min(48 - w // 2, 96 - w)), max(0, min(14 - h // 2, 28 - h))
        plan.append({'query': query, 'id': f'{stem}{counts[stem]}', 'x': min(x0 + 6, 95), 'y': min(y0 + 3, 27), 'w': w + 1, 'h': h + 1,
                     'label': st['label']})
    return plan


def script_every_kind(source):
    lines = ['# size 170x50', '# Every material: found with the shelf filter, placed at the centre,',
             '# dragged right 6 and down 3, then made a cell wider and taller.', 'wait 200']
    for step in every_kind_plan(source):
        lines += ['key /', f'text {step["query"]}', 'key enter', 'drag 113 22 119 25 66',
                  'key right shift', 'key down shift']
    lines += FIRST_SAVE
    return '\n'.join(lines) + '\n'


def check_every_kind(work, out):
    doc = project(work)
    plan = every_kind_plan(os.path.join(HERE))
    expect(len(doc['elements']) == len(plan), f'{len(doc["elements"])} pieces were placed, not {len(plan)}')
    wrong = []
    for step in plan:
        e = element(doc, step['id'])
        if abs(e['x'] - step['x']) > 1 or abs(e['y'] - step['y']) > 1 or (e['width'], e['height']) != (step['w'], step['h']):
            wrong.append(f'{step["label"]} ({step["id"]}): at {e["x"]},{e["y"]} {e["width"]}x{e["height"]}, '
                         f'wanted {step["x"]},{step["y"]} {step["w"]}x{step["h"]}')
    expect(not wrong, 'pieces that did not move or resize:\n  ' + '\n  '.join(wrong))


def check_editors(work, out):
    doc = project(work)
    e = element(doc, 'choice1')['fields']
    labels = [x.get('label') for x in e.get('entries', [])]
    expect(labels == ['Copper', 'Tidal', 'Pearl', 'Pearl'], f'entries after add, remove and move up: {labels}')
    expect(e.get('kind') == 'select', f'kind is {e.get("kind")}, not select')
    expect(e.get('selected') == 2, f'selected is {e.get("selected")}, not 2')
    expect(e.get('enabled') is False, f'enabled is {e.get("enabled")}, not off')
    sheet = screen(cells(os.path.join(work, 'editors-sheet.cells')))
    expect('Interaction' in sheet and 'takes the pointer' in sheet, 'the options sheet does not show the Interaction layer')


def check_timeline(work, out):
    new = screen(cells(os.path.join(work, 'timeline-new.cells')))
    expect(' 60 s ' in new, 'a new screen does not show a 60 s timeline')
    natural = screen(cells(os.path.join(work, 'timeline-natural.cells')))
    expect(' 12 s ' in natural, 'two waves of 4 s and 6 s did not give a 12 s timeline')
    chosen = screen(cells(os.path.join(work, 'timeline-chosen.cells')))
    expect(' 30 s ' in chosen and 'loop 12 s' in chosen, 'a typed length of 30 s, with the 12 s loop offered, is not shown')
    short = screen(cells(os.path.join(work, 'timeline-short.cells')))
    expect(' 8 s ' in short and '+1\u203a' in short, 'the key past a shortened end is not shown as out of range')
    for name, want in (('pressed', '8.4'), ('dragged', '7.4'), ('undone', '8.4'), ('stepped', '9.3')):
        frame = screen(cells(os.path.join(work, f'timeline-{name}.cells')))
        line = next(x for x in frame.split('\n') if 'loop 12 s' in x)
        expect(re.search(rf' {re.escape(want)} s ', line), f'{name}: the length is not {want} s: {line.strip()}')
        expect(re.search(r'\u2039\u2504{11}\u25cf\u2504{11}\u203a', line), f'{name}: the length has no track, or its knob is not in the middle: {line.strip()}')
    small = screen(cells(os.path.join(work, 'timeline-small.cells')))
    expect(re.search(r' 9\.3 s \S+ +\u2039\u2504+\u25cf\u2504+\u203a', small), 'at 80x24 the length has no track')
    doc = project(work)
    expect(abs(doc['seconds'] - 8) < 1e-6 and doc['secondsChosen'] is True, f'seconds {doc["seconds"]}, chosen {doc.get("secondsChosen")}')
    p2 = element(doc, 'progress2')
    keys = p2.get('motion', {}).get('x', {}).get('track', {}).get('keys', [])
    expect(any(abs(k.get('atUs', 0) - 20000000) <= 600000 for k in keys), f'the key at 20 s was not kept: {keys}')
    wave = p2['fields']['value']['expression']['round']['wave']
    expect(wave['periodUs'] == 6000000, f'the second wave period is {wave}')
    # The exported document loops what Argand Stage keyed, at the screen's length.
    run = subprocess.run([STUDIO, os.path.join(library(work), 'untitled.argand.json'), '--export', 'out'], cwd=work, capture_output=True, text=True, env=ENV)
    expect(run.returncode == 0, run.stdout + run.stderr)
    with open(os.path.join(work, 'out', 'scene.json')) as f:
        scene = json.load(f)
    slots = [c for c in scene['steps'] if c.get('id') == 'progress2__at']
    left = slots[0]['padding']['left']['expression']['round']['track']
    expect(left.get('repeat') == 'loop' and left['keys'][-1]['atUs'] == 8000000 and all(k['atUs'] <= 8000000 for k in left['keys']),
           f'the exported x track does not loop at 8 s: {left}')


SAMPLES = ['operations', 'form', 'logs', 'playing', 'viewer', 'agent']


def check_samples(work, out):
    """Each sample exports a C program that builds against the installed SDK and runs."""
    expect(PREFIX, 'run.py needs --prefix (the installed SDK) for the samples test')
    for name in SAMPLES:
        target = os.path.join(work, name)
        run = subprocess.run([STUDIO, '--sample', name, '--export', target], cwd=work, capture_output=True, text=True, env=ENV)
        expect(run.returncode == 0, f'{name}: export failed: {run.stdout}{run.stderr}')
        build = os.path.join(target, 'build')
        for step in (['cmake', '-S', os.path.join(target, 'c'), '-B', build, f'-DCMAKE_PREFIX_PATH={PREFIX}'],
                     ['cmake', '--build', build]):
            run = subprocess.run(step, capture_output=True, text=True)
            expect(run.returncode == 0, f'{name}: {" ".join(step[:2])} failed:\n{run.stdout[-3000:]}{run.stderr[-3000:]}')
            expect('warning' not in run.stdout + run.stderr or step[1] == '-S', f'{name}: the build warns:\n{run.stdout[-2000:]}{run.stderr[-2000:]}')
        exe = [os.path.join(build, f) for f in os.listdir(build) if os.access(os.path.join(build, f), os.X_OK) and os.path.isfile(os.path.join(build, f))]
        expect(len(exe) == 1, f'{name}: no single program in {build}: {exe}')
        run = subprocess.run(exe, capture_output=True, text=True, env=dict(ENV, ARGAND_APP_CHECK='4'), timeout=patient(300))
        expect(run.returncode == 0 and 'no command or frame refused' in run.stdout, f'{name}: the program failed:\n{run.stdout}{run.stderr}')
        print(f'  {name}: {run.stdout.strip()}')


def check_interaction(work, out):
    frames = [screen(cells(os.path.join(work, f'interaction-{k}.cells'))) for k in range(4)]
    expect('Accept the terms to send.' in frames[0] and 'CONFIRM' not in frames[0], 'the form did not start unvalidated')
    expect('Ready to send.' in frames[1] and '[x] I accept' in frames[1], 'checking the terms did not change the hint')
    expect('CONFIRM' in frames[2], 'Send did not show the confirmation')
    expect('CONFIRM' not in frames[3] and 'Sent' in frames[3], 'OK did not hide the confirmation and show the notification')


PAGES = ('one', 'two', 'three')


def prepare_pages(work):
    """A project of three pages, the second and third hidden, and a button for each. The button of page two also sets the
    text of page three, which is hidden, and focuses its mark."""
    sys.path.insert(0, HERE)
    import hostile
    document = hostile.project_file('Pages', 'plain')
    document['commands'], document['sources'] = [], []
    ink = {state: {'foreground': '#e8e0d0', 'background': '#101820'} for state in ('normal', 'focused', 'engaged')}
    parts = []
    for page in PAGES:
        parts += [{'op': 'box', 'id': f'page-{page}', 'parent': 'pages', 'kind': 'column'},
                  {'op': 'label', 'id': f'text-{page}', 'parent': f'page-{page}', 'text': f'This is page {page}.', 'foreground': '#ffffff'},
                  {'op': 'checkbox', 'id': f'mark-{page}', 'parent': f'page-{page}', 'label': f'mark {page}', 'checked': False, 'style': ink}]
    document['elements'] = [{'id': 'pages', 'op': 'box', 'name': 'pages', 'x': 4, 'y': 6, 'width': 40, 'height': 9, 'fields': {'kind': 'column'},
                             'parts': parts, 'data': {'hidden': ['page-two', 'page-three']}}]
    for k, page in enumerate(PAGES):
        rules = [{'when': 'activated', 'do': 'show' if other == page else 'hide', 'target': f'page-{other}'} for other in PAGES]
        if page == 'two':
            rules += [{'when': 'activated', 'do': 'set', 'target': 'text-three', 'field': 'text', 'value': 'This is page three. Set before.'},
                      {'when': 'activated', 'do': 'focus', 'target': 'mark-three'}]
        document['elements'].append({'id': f'go-{page}', 'op': 'button', 'name': f'go-{page}', 'x': 4 + 12 * k, 'y': 2, 'width': 9, 'height': 1,
                                     'fields': {'label': page.capitalize(), 'style': ink}, 'data': {'rules': rules}})
    with open(os.path.join(work, 'pages.argand.json'), 'w') as f:
        json.dump(document, f)


def check_pages(work, out):
    """A press shows one page and no other, whichever was shown; pressed for the page that is shown, it leaves the mark
    made there. In the compiled scene a rule shows a part only while the part is hidden."""
    frames = [screen(cells(os.path.join(work, f'pages-{k}.cells'))) for k in range(5)]
    for k, page in enumerate(('one', 'two', 'three', 'one', 'one')):
        shown = [p for p in PAGES if f'This is page {p}.' in frames[k]]
        expect(shown == [page], f'frame {k} shows the pages {shown}, not {page}')
    expect('This is page three. Set before.' in frames[2], 'the text set on page three while it was hidden is not there')
    expect('[x] mark one' in frames[3], 'the mark was not made')
    expect('[x] mark one' in frames[4], 'showing the page that is shown took its mark away')
    target = os.path.join(work, 'pages-out')
    studio(work, ['pages.argand.json', '--export', target], 'pages')
    with open(os.path.join(target, 'scene.json')) as f:
        shows = [c for t in json.load(f)['steps'] if t.get('op') == 'trigger' for c in t['commands'] if c['op'] not in ('remove', 'label', 'focus')]
    expect([(c['op'], c.get('unless')) for c in shows] == [('batch', f'page-{p}') for p in PAGES], f'the rules that show compile to {shows}')
    # A program exported by an Argand Stage up to 2.1.1, whose rules show a part by its commands alone, opens with its rules.
    with open(os.path.join(target, 'python', 'main.py')) as f:
        lines = f.read().split('\n')
    path, swapped = os.path.join(work, 'earlier.py'), 0
    for k, line in enumerate(lines):
        bare = re.sub(r'\{\\"op\\":\\"batch\\",\\"unless\\":\\"page-\w+\\",\\"commands\\":\[', '', line)
        if bare != line:
            head, tail = bare.rsplit(']}]}', 1)
            lines[k], swapped = head + ']}' + tail, swapped + 1
    expect(swapped == 3, f'{swapped} rules of the exported program show a part, not 3')
    earlier = '\n'.join(lines)
    with open(path, 'w') as f:
        f.write(earlier)
    for name, source in (('this Argand Stage', os.path.join(target, 'python', 'main.py')), ('an earlier one', path)):
        again = os.path.join(work, 'again')
        shutil.rmtree(again, ignore_errors=True)
        run = studio(work, ['--import', source, '--export', again], f'pages from {name}')
        with open(os.path.join(again, 'project.json')) as f:
            kept = sum(len((e.get('data') or {}).get('rules', [])) for e in json.load(f)['elements'])
        expect(kept == 11, f'a program exported by {name} opens with {kept} of its 11 rules:\n{run.stdout}{run.stderr}')


def prepare_restart(work):
    """A project of one text effect that reads the minute ten times a second."""
    sys.path.insert(0, HERE)
    import hostile
    document = hostile.project_file('Arrive', 'plain')
    document['commands'], document['sources'] = [], []
    document['elements'] = [{'id': 'title', 'op': 'text-effect', 'name': 'title', 'x': 1, 'y': 1, 'width': 30, 'height': 1,
                             'fields': {'text': 'minute', 'foreground': '#e8e0d0'},
                             'data': {'feeds': [{'field': 'text', 'source': 'clock', 'format': 'minute %M', 'intervalUs': 100000, 'restart': True}]}}]
    with open(os.path.join(work, 'arrive.argand.json'), 'w') as f:
        json.dump(document, f)


def check_restart(work, out):
    """The form names the three values of restart, and change is saved as the text the SDK reads."""
    for k, value in enumerate(('true', 'change', 'false')):
        shown = re.search(r'\brestart\s+(\w+)', ''.join(' ' if speck(c) or c in '·⋆' else c
                                                        for c in screen(cells(os.path.join(work, f'restart-{k}.cells')))))
        expect(shown and shown.group(1) == value, f'restart reads {shown and shown.group(1)}, not {value}')
    # Saved to the file it was opened from, which held true.
    feed = project(work, 'arrive.argand.json')['elements'][0]['data']['feeds'][0]
    expect(feed.get('restart') == 'change', f'the saved live data is {feed}')


def git(work, *args):
    run = subprocess.run(['git', '-C', library(work)] + list(args), capture_output=True, text=True)
    expect(run.returncode == 0, f'git {" ".join(args)}: {run.stderr}')
    return run.stdout


def check_library(work, out):
    expect('Show it in the public Gallery?' in screen(cells(os.path.join(work, 'library-question.cells'))),
           'the first save did not ask about the Gallery')
    expect(os.path.isdir(os.path.join(library(work), '.git')), 'the library is not a Git repository')
    log = git(work, 'log', '--format=%s')
    messages = log.strip().split('\n')
    print('  git log of the library:\n' + '\n'.join('    ' + m for m in messages))
    expect(messages[0] == 'Prepare Untitled for the Gallery' and messages[1].startswith('Restore') and
           messages[2:] == ['Save Untitled', 'Save Untitled', 'Allow the Gallery to show Untitled', 'Save Untitled'],
           f'the history is not three saves, the answer, a restore and a share: {messages}')
    doc = project(work)
    ops = [e['op'] for e in doc['elements']]
    expect(ops == ['label'], f'the restored screen is not the first version: {ops}')
    expect(doc.get('gallery', {}).get('share') == 'yes', f'the Gallery answer was not kept: {doc.get("gallery")}')
    shared = os.path.join(library(work), 'shared', 'untitled')
    for name in ('scene.json', 'project.json', 'preview.cells', 'README.md'):
        expect(os.path.exists(os.path.join(shared, name)), f'the submission has no {name}')
    expect(not git(work, 'status', '--porcelain').strip(), 'the library has uncommitted changes')
    expect(not git(work, 'remote').strip(), 'Argand Stage added a remote')


def check_demo(work, out):
    doc = project(work)
    expect(doc['seconds'] == 4, f'the demonstration did not make the timeline 4 s: {doc["seconds"]}')
    title, bar = element(doc, 'label1'), element(doc, 'progress1')
    expect(bar['y'] > title['y'], 'the bar was not moved under the title')
    keys = bar['fields']['value']['expression']['round']['track']['keys']
    expect([k['value'] for k in keys] == [62, 96] and keys[0].get('atUs', 0) == 0 and abs(keys[1]['atUs'] - 3000000) < 200000,
           f'the bar is not keyed 62 at 0 s and 96 at 3 s: {keys}')
    expect('C O D E' in screen(cells(os.path.join(work, 'demo-code.cells'))) or 'CODE' in unspaced(screen(cells(os.path.join(work, 'demo-code.cells')))),
           'the code sheet did not open')


def check_logs(work, out):
    frames = [cells(os.path.join(work, f'logs-{k}.cells')) for k in range(3)]
    first, second = screen(frames[0]), screen(frames[1])
    expect('access.log \u00b7 2.4 MB' in first, 'the detail pane does not start on access.log')
    expect('error.log \u00b7 180 KB' in second, 'selecting error.log did not change the detail pane')
    # The tail: design rows 15..25, columns 33..95.
    ox, oy = canvas_origin(frames[2])
    lines = [text(frames[2], oy + y, ox + 33, ox + 96).strip(' >') for y in range(15, 26)]
    lines = [l.strip() for l in lines if l.strip()]
    expect(lines and all('ERROR' in l for l in lines), f'the filtered tail holds other lines: {lines}')
    print('  filtered tail:\n' + '\n'.join('    ' + l for l in lines))


def check_inkin(work, out):
    grids = [cells(os.path.join(work, f'inkin-{k}.cells')) for k in 'abd']
    rows = []
    for grid in grids:
        ox, oy = canvas_origin(grid)
        # The sky's stars share the row: read the title alone.
        row = ''.join(' ' if (speck(c) or c in '\u00b7.+*\u22c6\u2726\u2727') else c for c in text(grid, oy + 5, ox + 3, ox + 37))
        rows.append(' '.join(row.split()))
    expect(rows[0] == 'Velvet Circuitry' and rows[2] == 'Lantern Protocol', f'the track did not change: {rows}')
    expect(rows[1] not in ('Velvet Circuitry', 'Lantern Protocol'), f'the new track appeared without its entrance: {rows}')


def label_inks(path):
    """The foreground of the first cell of each "A quiet line" on the stage, top to bottom."""
    grid = cells(path)
    inks = []
    x0 = canvas_origin(grid)[0]
    for y in range(size(grid)[1]):
        row = text(grid, y, x0)
        if 'A quiet line' in row:
            inks.append(grid[(x0 + row.index('A quiet line'), y)][1])
    return inks


def check_resources(work, out):
    doc = project(work)
    commands = {c['id']: c for c in doc['commands']}
    paint, material = commands.get('paint1'), commands.get('material1')
    expect(paint and paint['op'] == 'paint' and paint['kind'] == 'solid' and paint['solid']['space'] == 'oklch',
           f'no solid OKLCH paint made from nothing: {doc["commands"]}')
    expect(material and material['op'] == 'material' and material.get('ink') == 'paint1', f'the material is not inked with paint1: {material}')
    expect(element(doc, 'label1')['fields'].get('material') == 'material1', 'the material was not assigned to label1')
    ink = element(doc, 'label2')['fields']['foreground']
    expect(isinstance(ink, dict) and ink.get('space') == 'oklch' and ink.get('gamut') == 'clip', f'the keyed colour is not an OKLCH colour: {ink}')
    tracks = [c['expression']['track']['keys'] for c in ink['channels']]
    times = [k['atUs'] for k in tracks[0]]
    expect(len(times) == 2 and times[0] == 0 and 1500000 < times[1] < 3000000 and all([k['atUs'] for k in t] == times for t in tracks),
           f'the colour is not keyed at 0 s and near 2 s on every channel: {tracks}')
    expect([t[1]['value'] for t in tracks] == [0.8, 0.15, 30], f'the second key is not the typed oklch 0.8 0.15 30: {tracks}')
    # The frames: label1 in the paint's blue; label2 at its first colour, then at the typed one.
    # 0x59aaf8 and 0xff9783 are argand_color_to_rgba of oklch 0.72 0.14 250 and oklch 0.8 0.15 30.
    start, later = label_inks(os.path.join(work, 'resources-start.cells')), label_inks(os.path.join(work, 'resources-later.cells'))
    print(f'  inks at 0 s {[hex(i) for i in start]}, at {times[1] / 1e6:.2f} s {[hex(i) for i in later]}')
    # The frame is drawn a microsecond either side of the key: a step either way in a channel.
    def near(got, want):
        return len(got) == len(want) and all(all(abs((g >> s & 255) - (w >> s & 255)) <= 2 for s in (0, 8, 16)) for g, w in zip(got, want))
    expect(near(start, [0x59aaf8, 0xe2c1d1]) and near(later, [0x59aaf8, 0xff9783]), 'the frames do not show the material and the keyed colour')


def stock_materials(source):
    """The stock material names, from the scene vocabulary's own list."""
    text_ = open(os.path.join(source, '..', '..', '..', 'src', 'scene_assets.c')).read()
    start = text_.index('#define STOCK_MATERIALS')
    names = ' '.join(re.findall(r'"([^"]*)"', text_[start:text_.index('#define', start + 10)])).split()
    expect(len(names) >= 20 and 'oklch-hue' in names and 'pattern-plasma' in names, f'the stock material list was not read: {names}')
    return names


def check_materials(work, out):
    """Where a piece takes a material, the list names every stock material with what it is; picking one the screen
    already holds names that one, picking another makes it under its own name, and each of the screen's own
    materials is described in the list."""
    names = stock_materials(os.path.dirname(os.path.abspath(__file__)))
    listed = screen(cells(os.path.join(work, 'materials-list.cells')))
    missing = [n for n in names if not re.search(r'(?<![\w-])' + re.escape(n) + r'(?![\w-])', listed)]
    expect(not missing, f'the material list does not name these stock materials: {missing}\n{listed}')
    expect('material1' in listed and '+ new material' in listed, 'the list lost the screen\'s own material or the new one:\n' + listed)
    reused = screen(cells(os.path.join(work, 'materials-reused.cells')))
    expect("names material1, the screen's own oklch-hue material" in reused, 'picking oklch-hue did not say it names material1:\n' + reused)
    filtered = screen(cells(os.path.join(work, 'materials-filter.cells')))
    expect('pattern-plasma' in filtered and 'pattern-wave' not in filtered, 'typing did not narrow the list to pattern-plasma:\n' + filtered)
    own = screen(cells(os.path.join(work, 'materials-own.cells')))
    expect('The stock material pattern-plasma.' in own, 'the list does not say what the screen\'s own pattern-plasma is:\n' + own)
    doc = project(work)
    materials = {c['id']: c for c in doc['commands'] if c['op'] == 'material'}
    expect(sorted(materials) == ['material1', 'pattern-plasma'], f'the screen does not hold exactly the two materials: {doc["commands"]}')
    expect(materials['material1'].get('stock') == 'oklch-hue' and materials['pattern-plasma'] == {'op': 'material', 'id': 'pattern-plasma', 'stock': 'pattern-plasma'},
           f'the materials are not the two stocks: {materials}')
    expect(element(doc, 'label1')['fields'].get('material') == 'pattern-plasma', f'label1 does not name pattern-plasma: {element(doc, "label1")}')
    print(f'  {len(names)} stock materials listed; oklch-hue named the one held; pattern-plasma made and described')


def check_fields(work, out):
    expect(' 0 problems' in out, out[-3000:])


def check_readable(work, out):
    """Every op's every field laid out at 80x24, 100x30, 150x44 and 220x60, in the bar and the sheet: nothing cut off,
    and every number has its track."""
    expect(' 0 clipped' in out, out[-3000:])
    found = re.search(r'(\d+) numbers with a track of (\d+) cells or more', out)
    expect(found and int(found.group(1)) > 1000 and int(found.group(2)) >= 18, out[-3000:])
    print('  ' + out.strip().split('\n')[-1])


def check_choices(work, out):
    """Every choice and callback value the forms offer, for every starter and resource, set through the form: none refused."""
    expect(' 0 refused' in out, out[-4000:])
    # A camera flight's "+ add" makes a step the scene takes (a step needs a duration).
    refused_steps = [line for line in out.split('\n') if line.startswith('ADD') and 'flight.steps' in line]
    expect(not refused_steps, 'a flight step could not be added:\n' + '\n'.join(refused_steps[:5]))
    print('  ' + out.strip().split('\n')[-1])


def check_published(work, out):
    """A screen saved by the published Studio (fixtures/published-every-kind: its 47 starters placed by its own every_kind
    run) opens, and the scene takes and draws it. It names glyph styles as that Studio did ("layout": "upper-lower"):
    they open as the one list of glyph styles names them, and a name neither list has is refused."""
    expect('opened' in out and '47 pieces' in out, out)
    print('  ' + out.strip())
    fixture = os.path.join(HERE, 'fixtures', 'published-every-kind.argand.json')
    with open(fixture) as f:
        text = f.read()
    expect('"layout": "upper-lower"' in text, 'the fixture no longer names a glyph style as the earlier Argand Stage did')
    for name, opens in (('half-block', True), ('upper-lowest', False)):
        path = os.path.join(work, f'layout-{name}.json')
        with open(path, 'w') as f:
            f.write(text.replace('"layout": "upper-lower"', f'"layout": "{name}"'))
        run = subprocess.run([STUDIO, '--check-open', path], cwd=work, capture_output=True, text=True, env=ENV)
        said = run.stdout + run.stderr
        expect((run.returncode == 0 and '47 pieces' in said) == opens, f'a layout named {name} {"does not open" if opens else "opens"}: {said}')


def check_packs(work, out):
    """Every component of every pack placed through Argand Stage in two palettes, drawing in its box, drawing what the
    scene's place op draws in the same screen cell for cell, reading back from the saved project, and applied to a
    backdrop, a layer view and a model view where it says it applies."""
    expect(' 0 failed' in out, out[-4000:])
    # Every pack of the SDK is there, however many it has.
    folder = os.path.join(HERE, '..', '..', '..', 'packs')
    shipped = [name for name in os.listdir(folder) if name.endswith('.json') and re.search(r'"argand\.pack\.v[12]"', open(os.path.join(folder, name)).read(400))]
    found = re.search(r'components in (\d+) packs', out)
    expect(found and int(found.group(1)) == len(shipped), f'Argand Stage has {found and found.group(1)} packs, the SDK {len(shipped)}: {sorted(shipped)}')
    print('  ' + out.strip().split('\n')[-1])


def check_wheel(work, out):
    """The wheel moves the rows past the one in focus and changes no number it passes over, unless it is being typed on."""
    def shot(name, width=48):
        return [line[:width] for line in screen(cells(os.path.join(work, f'wheel-{name}.cells'))).split('\n')]

    def number(name, label):
        for line in shot(name):
            found = re.match(rf'\s*{label}\s+(-?[\d.]+)', no_sky(line))
            if found:
                return float(found.group(1))
        return None

    def row(name, label, width=120):
        return next((y for y, line in enumerate(shot(name, width)) if re.match(rf'[\s│┃]*[▸▾]?\s*{label}\b', line)), None)

    x = number('focused', 'x')
    expect(x is not None and row('focused', 'x') == 10, 'no x on the desk, or not where the wheel is used')
    expect(number('past', 'x') is None and number('past', 'y') is not None, f'four lines down the rows have not moved past x: {shot("past")}')
    expect(row('end', 'starts hidden', 48) is not None, f'the wheel does not reach the end of the desk with x in focus: {shot("end")}')
    expect(number('back', 'x') == x + 1, f'an arrow after the wheel did not step x and bring it back: {x} then {number("back", "x")}')
    expect(number('typed', 'x') == 23, f'the wheel over a 20 being typed on does not make it 23: {number("typed", "x")}')
    expect(row('section', 'filled') == 7, f'no open section in focus at the top of the sheet: {shot("section", 120)}')
    expect(row('section-past', 'filled') is None, f'the wheel does not move the sheet past an open section: {shot("section-past", 120)}')
    last = shot('section-end', 120)
    expect(last != shot('section-past', 120) and row('section-end', 'filled') is None, 'the wheel stops before the end of the sheet')
    expect(row('section-top', 'filled') == 7, 'the wheel does not go back to the top of the sheet')
    bar = element(project(work), 'progress1')
    expect(bar['x'] == 23 and bar['width'] == 30 and bar['fields'].get('value') == 62, f'the wheel changed the piece: {bar}')
    print(f'  x stays {x:g} under the wheel, goes to {x + 1:g} by a key and to 23 while typed on; the sheet to its end past an open section')


def check_pictures(work, out):
    """A picture's size and pixels change together; a paint's colour is a colour; Escape goes back where it came from."""
    def shot(name):
        return screen(cells(os.path.join(work, f'pictures-{name}.cells')))

    def says(name, wanted):
        last = shot(name).split('\n')[-1].strip()
        expect(wanted in last, f'{name}: the status line says {last!r}, not {wanted!r}')

    kinds = shot('kinds')
    for words in ('picture (image)', '3D shape (mesh)', 'TheDraw lettering (tdf-text)', 'cell art (art)'):
        expect(words in kinds, f'the kinds of resource do not list "{words}":\n{kinds}')
    made = ' '.join(' '.join(no_sky(line[:45]) for line in shot('made').split('\n')).split())
    expect('or coloured pixels, columns by rows.' in made and 'A Picture shows it' in made and 'A Model wears it' in made,
           f'a new picture does not say what it is and where it is used:\n{shot("made")}')
    says('wider', 'Now 3 by 2: 2 pixels added, each like the one at the edge beside it.')
    says('shorter', 'Now 3 by 1: 3 pixels cut. Undo brings them back.')
    expect('3 by 2' in shot('undone'), f'one undo did not bring the cut pixels back:\n{shot("undone")}')
    says('added', 'Now 3 by 3: 3 pixels added')
    says('removing', 'pixels are columns by rows: make either smaller to cut some')
    expect('R E S O U R C E S' in shot('back') and 'image1' in shot('back'), f'Escape did not go back to the screen\'s page:\n{shot("back")}')
    solid = shot('solid')
    expect('#' not in solid.split('solid', 1)[1].split('\n')[0] or 'oklch' in solid, f'the paint\'s colour is not shown as one:\n{solid}')
    expect('NEW THEDRAW FONT' in unspaced(shot('font')).upper() or 'new TheDraw font' in shot('font'), f'lettering with no font did not ask for the font:\n{shot("font")}')
    says('font', 'Lettering is written in a font, so the font first')
    says('nofont', 'No font was made.')
    expect('R E S O U R C E S' in shot('nofont'), f'Escape did not leave the form of a new font:\n{shot("nofont")}')
    expect('C O M P O N E N T' in shot('placed') and 'enter a path' not in shot('placed'), f'a piece placed while a file was asked for is not on the desk:\n{shot("placed")}')
    expect('1 not taken with these options' in shot('refused'), f'the list does not say that a choice is left out:\n{shot("refused")}')
    expect('$[' not in shot('refused') and 'Invalid' not in shot('refused'), f'what the scene says of a bad colour is shown raw:\n{shot("refused")}')
    doc = project(work)
    label = next(e for e in doc['elements'] if e['op'] == 'label')
    expect(label['fields']['foreground'].get('gamut') != 'reject', f'what was refused was kept: {label["fields"]["foreground"]}')
    image = next(c for c in doc['commands'] if c['op'] == 'image')
    expect(image['size'] == {'columns': 3, 'rows': 3}, f'the picture is {image["size"]}')
    a, b, c, d = '#6fa8dc', '#e3e1cb', '#2d4a7a', '#b9a6ff'
    expect(image['pixels'] == [a, b, b, c, d, d, c, d, d], f'the picture\'s pixels are {image["pixels"]}')
    paint = next(c for c in doc['commands'] if c['op'] == 'paint')
    expect(paint['solid']['space'] == 'oklch' and abs(paint['solid']['channels'][0] - 0.7442) < 0.001 and set(paint['solid']) == {'space', 'channels', 'alpha'},
           f'#ff8800 was not kept as the space and channels a paint takes: {paint["solid"]}')
    print('  a picture made wider, shorter, taller, with its pixels; a paint\'s colour; two ways back; refusals in words')


# The person's own: two gauges made from one that ships (the second through the first) and a note made from nothing.
SHELF_OWN = {'format': 'argand.pack.v2', 'name': 'my-components', 'title': 'My components', 'version': '1.0.0',
             'description': 'What I made.', 'components': [
                 {'name': 'my-gauge', 'title': 'My gauge', 'description': 'A gauge of mine.',
                  'base': {'pack': 'operations', 'component': 'gauge-eighths-right'}, 'size': [32, 2]},
                 {'name': 'my-gauge-two', 'title': 'My second gauge', 'description': 'Made from mine.',
                  'base': {'component': 'my-gauge'}, 'size': [34, 2]},
                 {'name': 'my-note', 'title': 'My note', 'description': 'Mine alone.', 'size': [20, 1],
                  'commands': [{'op': 'label', 'id': '$id', 'text': 'mine'}]}]}


def prepare_shelf_components(work):
    folder = os.path.join(library(work), 'packs')
    os.makedirs(folder)
    with open(os.path.join(folder, 'my-components.json'), 'w') as f:
        json.dump(SHELF_OWN, f)


def check_shelf_components(work, out):
    """The shelf lists by what things are: packs/components.json's groups and components, each with its looks on its
    board, and under it the person's own components whose chain of bases ends at one of them, wherever that chain
    runs; the person's own made from nothing under YOUR OWN; a look placed from the board follows its component."""
    top = screen(cells(os.path.join(work, 'shelf-0.cells')))
    expect('T E X T' in top and 'C O N T R O L S' in top and re.search(r'Progress bar +17\b', top),
           f'the shelf does not list the components by group, Progress bar with its 15 looks and the 2 made from them:\n{top}')
    end = screen(cells(os.path.join(work, 'shelf-2.cells')))
    expect('S C R E E N S' in end and 'Y O U R   O W N' in end and 'My note' in end and 'My gauge' not in end,
           f'the end of the shelf does not hold the screens and only the person\'s own that stand under nothing:\n{end}')
    board = screen(cells(os.path.join(work, 'shelf-1.cells')))
    expect('Smooth gauge' in board and 'My gauge, of your own' in board and 'My second gauge, of your own' in board,
           f'Progress bar\'s board does not show its looks and the person\'s own made from them:\n{board}')
    # A word that no starter says of itself is looked up in the list of components; a word of nothing stays one.
    for name in ('photo', 'pictures'):
        found = screen(cells(os.path.join(work, f'shelf-{name}.cells')))
        expect(all(label in found for label in ('Moving picture', 'Pixel art')) and 'Nothing by that name' not in found,
               f'"{name}" does not find the pictures on the shelf:\n{found}')
    nothing = screen(cells(os.path.join(work, 'shelf-nothing.cells')))
    expect('Nothing by that name.' in nothing, f'a word of nothing found something:\n{nothing}')
    doc = project(work)
    placed = [e for e in doc['elements'] if e.get('placed', {}).get('component') == 'my-gauge']
    expect(len(placed) == 1 and placed[0]['placed'].get('pack') == 'my-components',
           f'the gauge placed from the board does not follow its component: {[(e["id"], e.get("placed")) for e in doc["elements"]]}')
    ops = sorted(e['op'] for e in doc['elements'] if 'placed' not in e)
    expect(ops == ['label', 'progress'], f'the Label row and the filter did not place a label and a progress bar: {ops}')


def prepare_pack_broken(work):
    """A pack of one's own that is not one."""
    folder = os.path.join(library(work), 'packs')
    os.makedirs(folder)
    with open(os.path.join(folder, 'my-components.json'), 'w') as f:
        f.write('{"format":"argand.pack.v1","name":"my-components","title":"Mine","components":[{"name":"x","op":"no-such-op"}]}')


def check_pack_broken(work, out):
    """A pack that cannot be taken is said, on the packs sheet and where Argand Stage was started; the others are there."""
    sheet = screen(cells(os.path.join(work, 'pack-broken.cells')))
    expect('1 left out. your own pack, my-components.json' in sheet, f'the packs sheet does not say that a pack was left out:\n{sheet}')
    expect('Smooth gauge' in sheet, f'the other packs are not listed:\n{sheet}')
    expect('my-components.json' in out, f'Argand Stage did not name the file it could not read: {out!r}')
    print('  a damaged pack of one\'s own is named, and the rest are listed')


def check_pack_sheet(work, out):
    opened = screen(cells(os.path.join(work, 'pack-0.cells')))
    expect('PACKS' in unspaced(opened) and 'ready components' in opened and 'Smooth gauge' in opened, 'the packs sheet did not open on its list')
    expect('CPU %' in screen(cells(os.path.join(work, 'pack-1.cells'))), 'the metric tile was not placed on the stage')
    doc = project(work)
    pieces = {e['id']: e for e in doc['elements']}
    tile = next((e for e in doc['elements'] if any(p.get('id', '').endswith('-value') for p in e.get('parts', []))), None)
    expect(tile is not None and tile['op'] == 'panel', f'no metric tile with its parts in the saved screen: {list(pieces)}')
    button = next((e for e in doc['elements'] if any(p.get('id', '').endswith('-state') for p in e.get('parts', []))), None)
    expect(button is not None, 'the arm button was not placed with its parts')
    rules = (button.get('data') or {}).get('rules', [])
    expect(len(rules) == 2 and rules[0]['do'] == 'set' and rules[0]['when'] == 'activated' and rules[0]['source'].endswith('-button'),
           f'the arm button did not bring its rules: {rules}')
    sky = next((e for e in doc['elements'] if e['op'] == 'backdrop'), None)
    expect(sky is not None, 'no backdrop on the screen')
    flight = sky['fields'].get('view', {}).get('camera', {}).get('flight', {})
    expect(flight.get('kind') == 'orbit' and sky['fields']['view'].get('background'), f'the orbit flight was not merged into the backdrop: {sky["fields"].get("view")}')
    path = os.path.join(library(work), 'packs', 'my-components.json')
    expect(os.path.exists(path), 'saving the selection did not write the pack of your own')
    with open(path) as f:
        mine = json.load(f)
    component = mine['components'][0]
    # The sky was placed from the sky pack's night sky: saved, it is made from that one and says only what differs,
    # the flight, with colours as roles.
    own = component.get('parts', {}).get('$id', {})
    expect(mine['format'] == 'argand.pack.v2' and component.get('base') == {'pack': 'sky', 'component': 'night-sky'} and
           own.get('view', {}).get('camera', {}).get('flight', {}).get('kind') == 'orbit' and 'commands' not in component,
           f'the saved component is not the night sky with its flight: {component}')
    expect(sky.get('placed', {}).get('pack') == 'my-components' and sky['placed'].get('component') == component['name'],
           f'the saved sky does not follow the component it was saved as: {sky.get("placed")}')
    listed = screen(cells(os.path.join(work, 'pack-2.cells')))
    expect('(yours)' in listed and 'from Untitled' in listed, 'the saved component is not listed as yours')


def check_pack_follow(work, out):
    """A placed component follows its component: changed and saved again, the component reaches the other one
    placed from it, which then is taken apart."""
    followed = screen(cells(os.path.join(work, 'follow-1.cells')))
    expect('1 placed from it took the change' in followed, f'saving the component again did not say the other took the change:\n{followed}')
    apart = screen(cells(os.path.join(work, 'follow-2.cells')))
    expect('is ordinary pieces now' in apart, f'taking it apart did not say so:\n{apart}')
    doc = project(work)
    skies = [e for e in doc['elements'] if e['op'] == 'backdrop']
    expect(len(skies) == 2, f'not two skies on the screen: {[e["id"] for e in doc["elements"]]}')
    first, second = skies
    flight = lambda e: e['fields'].get('view', {}).get('camera', {}).get('flight', {}).get('kind')
    expect(flight(first) == 'orbit' and first.get('placed', {}).get('component') == first['id'],
           f'the first sky is not its own component with the flight: {first.get("placed", {}).get("component")}, {flight(first)}')
    expect(flight(second) == 'orbit', f'the second sky did not take the flight its component was given: {second["fields"].get("view")}')
    expect('placed' not in second, 'the second sky still follows its component after it was taken apart')
    with open(os.path.join(library(work), 'packs', 'my-components.json')) as f:
        mine = json.load(f)
    component = next(c for c in mine['components'] if c['name'] == first['id'])
    expect(component.get('base') == {'pack': 'sky', 'component': 'night-sky'},
           f'saved again as itself, the component did not keep its own base: {component.get("base")}')
    print('  a placed component follows its component, keeps nothing of its own here, and is taken apart')


def check_pack_levels(work, out):
    """A placed component's desk says who set each value, under it: from the component, stock, or set here, bright,
    with x to put it back. Backspace puts a value set here back too, and clears nothing the component gives."""
    def desk(name):
        grid = cells(os.path.join(work, f'levels-{name}.cells'))
        plain = lambda y: ''.join(' ' if speck(c) else c for c in text(grid, y))
        lines = [plain(y)[:66] for y in range(size(grid)[1])]
        return grid, lines, plain(size(grid)[1] - 1).strip()

    def under(lines, label, value=None):
        """The line under a field's row on the desk, below its parts, and the row's value."""
        for k, line in enumerate(lines[16:], 16):
            found = re.match(r'\s+[▸▾]?\s*' + re.escape(label) + r'\s{2,}(\S.*?)?\s*(?:\+ add|▾)?\s*[┃│]?$', line)
            if found:
                return lines[k + 1].strip(' ┃│'), (found.group(1) or '').strip(), k + 1
        raise Failure(f'no row {label} on the desk:\n' + '\n'.join(lines))

    grid, lines, said = desk('placed')
    expect(any(line.strip(' ┃│') == 'placed from Night sky' for line in lines), 'the desk does not say what the piece was placed from')
    expect(under(lines, 'layers')[0] == 'from Night sky', f'layers: {under(lines, "layers")}')
    expect(under(lines, 'view')[0] == 'from Night sky', f'view: {under(lines, "view")}')
    expect(under(lines, 'window background')[0] == 'stock', f'window background: {under(lines, "window background")}')

    grid, lines, said = desk('here')
    layers, value, at = under(lines, 'layers')
    expect(layers == 'set here  x' and value == '2 rows', f'a layer added: {layers!r}, {value!r}')
    window, value, _ = under(lines, 'window background')
    expect(window == 'set here  x' and value == 'linear', f'a window background chosen: {window!r}, {value!r}')
    # Set here is bright; the component's is dim.
    light = lambda c: sum((c >> s) & 255 for s in (0, 8, 16))
    x = lines[at].index('set here')
    here = light(grid[(x, at)][1])
    _, _, view = under(lines, 'view')
    there = light(grid[(lines[view].index('from'), view)][1])
    expect(here > there, f'set here is not brighter than what the component gives: {here} against {there}')

    grid, lines, said = desk('x')
    expect(under(lines, 'layers')[:2] == ('from Night sky', '1 row'), f'x did not put the layers back: {under(lines, "layers")}')
    expect(said == 'layers is back to what Night sky gives it.', f'x said: {said!r}')
    expect(under(lines, 'window background')[0] == 'set here  x', 'x on the layers changed the window background too')

    grid, lines, said = desk('stock')
    expect(under(lines, 'window background')[:2] == ('stock', '—'), f'Backspace: {under(lines, "window background")}')
    expect(said == 'window background is back to its default: its component does not set it.', f'Backspace said: {said!r}')

    grid, lines, said = desk('kept')
    expect(under(lines, 'layers')[:2] == ('from Night sky', '1 row'), f'Backspace on the layers: {under(lines, "layers")}')
    expect(said == "layers is what Night sky gives it: there is nothing of this piece's own to clear.", f'Backspace said: {said!r}')
    print('  a placed component says who set each value; x and Backspace put back what is set here')


def check_pack_base(work, out):
    """The desk's buttons of a placed component: change the base refuses a shipped component and offers to keep one;
    keep as a component makes one of your own; change the base writes a piece's changes into its own component, the
    others placed from it take them, through a component made from it too, and undo and redo take the component back
    and forth."""
    def said(name):
        grid = cells(os.path.join(work, f'base-{name}.cells'))
        plain = lambda y: ''.join(' ' if speck(c) else c for c in text(grid, y))
        lines = [plain(y)[:66] for y in range(size(grid)[1])]
        return lines, re.sub(r'\s+', ' ', ' '.join(plain(y) for y in range(size(grid)[1] - 2, size(grid)[1]))).strip()

    def origin(lines, label):
        """A field's value on the desk and the line under it that says who set it."""
        for k, line in enumerate(lines[16:], 16):
            found = re.match(r'\s+[▸▾]?\s*' + re.escape(label) + r'\s{2,}(\S+)', line)
            if found:
                return found.group(1), lines[k + 1].strip(' ┃│')
        raise Failure(f'no row {label} on the desk:\n' + '\n'.join(lines))

    def notes(lines):
        return [line.strip(' ┃│') for line in lines]

    lines, status = said('shipped')
    expect('Night sky ships with Argand and stays as it is: keep as a component makes one of your own from it' in status,
           f'change the base on a shipped component said: {status!r}')
    lines, status = said('kept')
    expect('saved as my-components/backdrop1' in status, f'keep as a component said: {status!r}')
    expect('placed from backdrop1 from Untitled' in notes(lines) and 'made from Night sky' in notes(lines),
           'kept, the piece does not follow its new component, made from Night sky:\n' + '\n'.join(lines))
    lines, _ = said('first-before')
    expect(origin(lines, 'window background') == ('—', 'stock'), f'the first sky before: {origin(lines, "window background")}')
    lines, status = said('changed')
    expect(status.startswith('backdrop1 from Untitled changed: 1 more placed here took it. Undo puts it back.'), f'change the base said: {status!r}')
    expect(origin(lines, 'window background') == ('linear', 'from backdrop1 from Untitled'),
           f'after change the base: {origin(lines, "window background")}')
    lines, _ = said('first-after')
    expect(origin(lines, 'window background') == ('linear', 'from backdrop1 from Untitled'),
           f'the first sky did not take the change: {origin(lines, "window background")}')
    lines, _ = said('undone')
    expect(origin(lines, 'window background') == ('linear', 'set here  x'), f'after undo: {origin(lines, "window background")}')
    lines, _ = said('redone')
    expect(origin(lines, 'window background') == ('linear', 'from backdrop1 from Untitled'), f'after redo: {origin(lines, "window background")}')
    # The chain: backdrop2 is made from backdrop1, and both pieces of it take backdrop1's change.
    lines, status = said('chain')
    expect(status.startswith('backdrop1 from Untitled changed: 2 more placed here took it.'), f'change the base of a chain said: {status!r}')
    lines, _ = said('third')
    expect('placed from backdrop2 from Untitled' in notes(lines) and 'made from backdrop1 from Untitled' in notes(lines),
           'the third sky does not follow backdrop2, made from backdrop1:\n' + '\n'.join(lines))
    expect(origin(lines, 'stage') == ('solid', 'from backdrop1 from Untitled'), f'the third sky: {origin(lines, "stage")}')
    expect(origin(lines, 'window background') == ('—', 'stock'), f'the third sky kept a window background: {origin(lines, "window background")}')
    with open(os.path.join(library(work), 'packs', 'my-components.json')) as f:
        mine = {c['name']: c for c in json.load(f)['components']}
    expect(sorted(mine) == ['backdrop1', 'backdrop2'], f'the pack holds {sorted(mine)}')
    expect(mine['backdrop1'].get('base') == {'pack': 'sky', 'component': 'night-sky'} and mine['backdrop1'].get('parts') == {'$id': {'stage': 'solid'}},
           f'backdrop1 is {mine["backdrop1"].get("base")}, {mine["backdrop1"].get("parts")}')
    expect(mine['backdrop2'].get('base') == {'pack': 'my-components', 'component': 'backdrop1'} and not mine['backdrop2'].get('parts'),
           f'backdrop2 is {mine["backdrop2"].get("base")}, {mine["backdrop2"].get("parts")}')
    skies = {e['id']: e for e in project(work)['elements'] if e['op'] == 'backdrop'}
    expect(sorted(skies) == ['backdrop1', 'backdrop2', 'backdrop3'], f'the skies are {sorted(skies)}')
    for sky, component in (('backdrop1', 'backdrop1'), ('backdrop2', 'backdrop2'), ('backdrop3', 'backdrop2')):
        fields, placed = skies[sky]['fields'], skies[sky].get('placed', {})
        expect(placed.get('component') == component and fields.get('stage') == 'solid' and 'windowBackground' not in fields,
               f'{sky}: placed from {placed.get("component")}, stage {fields.get("stage")}, window background {fields.get("windowBackground")}')
    expect([b.get('name') for b in skies['backdrop3']['placed'].get('bases', [])] == ['backdrop1'],
           'the third sky does not keep the base its component is made from')
    print('  keep as a component, change the base with undo and redo, and through a chain')


def check_help(work, out):
    """The help says every key, whole: its descriptions are wrapped inside its box and nothing of the desk shows
    through it. At 80x24 it does not fit: the arrows, Page Down, End and Home move through it, its last row says
    how much is below, and the keys of the buttons a narrow bar hides are reached. Another key closes it. At 200x76
    it shows everything at once and says so; at 120x30 its title is its own."""
    def shot(name):
        return cells(os.path.join(work, f'help-{name}.cells'))

    def box(name):
        """The help's rows between its frame's sides, top to bottom; and the frame's width."""
        grid = shot(name)
        rows = []
        for y in range(size(grid)[1]):
            line = text(grid, y)
            found = re.search(r'[│┃]([^│┃]*)[│┃]', line)
            if found and rows is not None:
                rows.append(found.group(1))
        return rows

    def last(name):
        rows = [r for r in box(name) if r.strip()]
        return rows[-1].strip() if rows else ''

    last_lines = ('leave; asks first when changes are not saved. ctrl+c too, when no row is in focus',)
    hidden = ('the sample screens: open one to see how it is made', 'ready components: preview, place, apply a flight',
              'the library: saved screens, their history, share', 'the menu: every function of the top bar')
    top = screen(shot('top'))
    expect('H O W   A R G A N D   S T A G E   W O R K S' in top, 'the help did not open')
    inside = '\n'.join(box('top'))
    # Nothing of the desk shows through: the shelf's words and the stage's ruler are not inside the box.
    for word in ('DETAILS', 'L A Y E R S', 'type to filter', 'pause'):
        expect(word not in inside, f'the desk shows through the help: "{word}" is inside its box')
    # Wrapped, not cut: an entry longer than the line goes on under itself.
    flat = re.sub(r'\s+', ' ', inside)
    expect('click a component place it at the centre of the stage, selected; they are under BUILD' in flat, 'the first entry is not whole')
    expect('filter the components; enter places the first match' in flat, f'a long entry is cut at the box instead of wrapped')
    found = re.match(r'(\d+) more below: arrows, page down, wheel · other keys close', last('top'))
    expect(found, f'the help does not say how much is below it: {last("top")!r}')
    below = int(found.group(1))
    expect(below >= 10, f'at 80x24 the help says only {below} lines are below')
    expect(not any(line in flat for line in hidden + last_lines), 'at 80x24 the help shows its end without being moved')
    # Down moves one line; Page Down moves on; the count follows.
    found = re.match(r'(\d+) more below', last('down'))
    expect(found and int(found.group(1)) == below - 1, f'Down did not move the help by one line: {last("down")!r}')
    expect('place it at the centre of the stage' not in '\n'.join(box('down')), 'Down left the first entry in place')
    found = re.match(r'(\d+) more below', last('page'))
    expect(found and int(found.group(1)) == below - 7, f'Page Down did not move the help by six lines more: {last("page")!r}')
    # End shows the last entries: the keys of what a narrow bar hides, and how to leave.
    end = re.sub(r'\s+', ' ', '\n'.join(box('end')))
    for line in hidden + last_lines:
        expect(line in end, f'the end of the help does not show "{line}"')
    expect(last('end') == 'the end: arrows, page up, wheel · other keys close', f'the end of the help does not say it is the end: {last("end")!r}')
    expect('\n'.join(box('home')) == inside, 'Home did not go back to the top of the help')
    # Another key closes it, and does nothing else.
    closed = screen(shot('closed'))
    expect('H O W   A R G A N D   S T A G E' not in closed and 'A quiet line' in closed, 'a key that does not move the help did not close it, or did more')
    # Tall enough: everything at once, and Down closes it as any key does.
    whole = re.sub(r'\s+', ' ', '\n'.join(box('whole')))
    expect('place it at the centre of the stage, selected' in whole and all(line in whole for line in hidden + last_lines),
           'at 200x76 the help does not show all of itself')
    expect(last('whole') == 'any key or a click closes this', f'the whole help does not say how to close it: {last("whole")!r}')
    expect('H O W   A R G A N D   S T A G E' not in screen(shot('whole-closed')), 'a key did not close the whole help')
    # At 120x30 the box reaches the top bar's row: its title is its own, not mixed with the bar's words.
    expect('H O W   A R G A N D   S T A G E   W O R K S' in screen(shot('120')), 'at 120x30 the title of the help is mixed with what is under it')
    # No key is cut: at 60x24 the keys' column holds the longest of them, and at 44x20 each key has a row of its own.
    narrow = '\n'.join(box('narrow'))
    expect('right-drag  ctrl+drag' in narrow and '…' not in narrow, 'at 60x24 a key of the help is cut')
    tight = box('tight')
    expect(any(r.strip() == 'right-drag  ctrl+drag' for r in tight) and '…' not in '\n'.join(tight),
           'at 44x20 a key of the help does not have a row of its own, whole')
    expect(any(r.strip() == 'HOW ARGAND STAGE WORKS' for r in tight), 'at 44x20 the title of the help does not fit its box')
    # In a window narrower than the sentence, the last row says the part that matters, whole.
    expect(re.match(r'\d+ more below: arrows move$', last('narrow')), f'at 60x20 the last row of the help is cut: {last("narrow")!r}')
    print(f'  help: {below} lines below at 80x24, reached by Down, Page Down and End; whole at 200x76; nothing shows through')


def check_desk_keys(work, out):
    """Backspace and Delete on a row of the desk never remove the piece. On its width and height they clear the value
    to type another: Escape and Enter on nothing keep the old one, a number sets it. A width beyond the largest
    screen is held at the largest screen's and the status line says so."""
    def shot(name):
        return cells(os.path.join(work, f'desk-{name}.cells'))

    def status(name):
        grid = shot(name)
        return text(grid, size(grid)[1] - 1)

    def row(name, label):
        """The value shown on the desk's row of that name."""
        for line in screen(shot(name)).split('\n'):
            found = re.match(rf'\s*{label}\s+(\S+)', line[:44])
            if found:
                return found.group(1)
        return None

    def there(name):
        expect('label1' in text(shot(name), 6, 0, 47), f'{name}: the piece is gone from the desk: {text(shot(name), 6, 0, 47).strip()}')

    there('focused')
    expect(row('focused', 'width') == '18', f'the label was not placed 18 wide: {row("focused", "width")}')
    # Backspace on the width: the piece stays, the value is cleared to be typed.
    there('cleared')
    # Cleared, the field shows only its caret, which blinks: the dump may come in either half of a blink.
    expect(row('cleared', 'width') in ('\u258f', None) and 'width' in screen(shot('cleared')) and 'width: type the new value and press Enter' in status('cleared'),
           f'Backspace on the width did not clear it to be typed: shown {row("cleared", "width")}, said {status("cleared").strip()}')
    there('kept')
    expect(row('kept', 'width') == '18', f'Escape did not keep the width: {row("kept", "width")}')
    there('set')
    expect(row('set', 'width') == '12', f'a width typed after Backspace was not set: {row("set", "width")}')
    # Delete on the height, then Enter on nothing: kept, and said.
    there('empty')
    expect(row('empty', 'height') == '1' and 'height is as it was: nothing was typed.' in status('empty'),
           f'Enter on an empty height did not keep it: shown {row("empty", "height")}, said {status("empty").strip()}')
    # Refused: a width of ten million is held at the largest screen's, and Argand Stage goes on.
    there('limited')
    expect(row('limited', 'width') == '4000' and 'width is 4000, as far as a piece goes: the largest screen is 4000 by 2000 cells.' in status('limited'),
           f'a width of 10000000 was not held at 4000 and said: shown {row("limited", "width")}, said {status("limited").strip()}')
    # Delete on each of the twelve rows under the height: whatever each row does with it, the piece stays.
    there('walked')
    saved = project(work)['elements']
    expect([(e['id'], e['width'], e['height']) for e in saved] == [('label1', 4000, 1)], f'the saved screen is not the one label, 4000 by 1: {saved}')
    print('  Backspace and Delete cleared, kept and set a size without removing the piece; 10000000 was held at 4000')


def check_typing(work, out):
    """What is typed on a row is taken, or said and kept: by a press elsewhere, by a command, and by a paste."""
    def shot(name):
        return cells(os.path.join(work, f'typing-{name}.cells'))

    def said(name):
        grid = shot(name)
        return text(grid, size(grid)[1] - 1).strip()

    def value(name, label):
        """What the desk's row of that name shows, up to the next gap. The specks of the sky are blanks."""
        for line in screen(shot(name)).split('\n'):
            line = no_sky(line[:46])
            found = re.match(rf'\s*{label}\s{{2,}}(\S.*?)(?:\s{{2,}}|\s*[\u25c7\u223f]|\s*$)', line)
            if found:
                return found.group(1).replace('\u258f', '').strip()
        return None

    def shows(name, label, wanted, why):
        expect(value(name, label) == wanted, f'{why}: {label} shows {value(name, label)!r}, not {wanted!r}')

    def says(name, wanted):
        expect(wanted in said(name), f'{name}: the status line says {said(name)!r}, not {wanted!r}')

    filtered = screen(shot('filter'))
    expect('Label' in filtered and 'Progress' not in filtered, 'a paste did not go into the filter of the shelf:\n' + filtered)
    shows('open', 'x', '7', 'typing over x')
    # A press on an empty part of the stage: the value is taken, not dropped.
    shows('again', 'x', '7', 'a press on the stage threw away what was typed')
    shows('over', 'x', '9', 'a paste over the row in focus')
    shows('caret', 'y', '251', 'typing at the end and at the start of 5')
    shows('inserted', 'y', '27', 'Enter on it, past the last row')
    shows('taken-back', 'y', '27', 'Ctrl+Z while typing a 9 over it')
    says('taken-back', 'What was typed is gone')
    shows('least', 'y', '0', 'typing -5')
    says('least', 'y is 0: that is the least it takes.')
    shows('whole', 'width', '4', 'typing 3.6')
    says('whole', 'width is 4: it takes whole numbers.')
    shows('pasted', 'text', 'Pasted', 'a paste over a text that is open')
    # Ctrl+S while typing takes the value and saves it.
    shows('saved', 'text', 'One, Pasted', 'Ctrl+S while typing')
    shows('pressed', 'text', 'One,X Pasted!', 'a press in what is typed')
    label = element(project(work), 'label1')
    expect((label['x'], label['y'], label['width'], label['fields']['text']) == (9, 0, 4, 'One,X Pasted!'), f'the saved screen does not hold what was typed: {label}')
    shows('most', 'columns', '4000', 'typing 5000')
    says('most', 'columns is 4000: that is the most it takes here.')
    says('long', 'A name holds 63 bytes, and this one has 80')
    expect('A name that' in screen(shot('long')), 'the name that was refused did not stay in its row')
    shows('short', 'name', 'Short', 'Ctrl+U and another name')
    words = screen(shot('picker'))
    expect('palette' in words and 'No such name' not in words and 'Nothing by' not in words, 'Backspace took half a letter out of the filter of the picker:\n' + words)
    print('  taken by a press on the stage and by Ctrl+S; chosen, inserted, taken back; three numbers and a name said; pasted in three places')


def copying(work, source):
    """Ctrl+C copies: with a row in focus its value, while typing what is typed. In a terminal of our own, where the text
    arrives as the terminal's own order to set its clipboard."""
    import base64
    import fcntl
    import pty
    import select
    import signal
    import struct
    import termios
    import time
    master, slave = pty.openpty()
    fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack('HHHH', 36, 120, 0, 0))
    env = dict(ENV, TERM='xterm-256color', COLORTERM='truecolor', LC_ALL='C.UTF-8')
    process = subprocess.Popen([STUDIO], cwd=work, env=env, stdin=slave, stdout=slave, stderr=subprocess.PIPE, start_new_session=True)
    os.close(slave)
    data = bytearray()

    def read(seconds, wanted=None):
        # Until it is there, bytes or a pattern. A copy can come in two reads, so a pattern names its end too.
        end = time.monotonic() + seconds
        while time.monotonic() < end and not (wanted and (wanted in data if isinstance(wanted, bytes) else wanted.search(data))):
            if select.select([master], [], [], 0.1)[0]:
                try:
                    data.extend(os.read(master, 65536))
                except OSError:
                    return

    def copied(words):
        return b'\x1b]52;c;' + base64.b64encode(words.encode()) + b'\x07'

    def send(keys, seconds=1.0, wanted=None):
        os.write(master, keys)
        read(seconds, wanted)

    def said():
        # What the terminal was last told to write, and whether Argand Stage is still there.
        words = re.sub(rb"\x1b(\[[0-9;:?<>=]*[ -/]*[@-~]|\][^\x07\x1b]*(\x07|\x1b\\)|.)", b" ", bytes(data)).decode("utf-8", "replace")
        return f"exit {process.poll()}; the last of {len(data)} bytes says: " + re.sub(r"[\s\u2580]+", " ", words)[-700:]
    try:
        read(3)
        send(b'/')
        send(b'Label')
        send(b'\r', 2)
        # A press on the label's text: the desk's row 26 from the top, as in typing.script.
        send(b'\x1b[<0;27;26M\x1b[<0;27;26m')
        send(b'\x03', 20, copied('A quiet line'))
        expect(copied('A quiet line') in data, f'Ctrl+C on the row of the label did not copy its text: {said()}')
        send(b'Other words')
        send(b'\x03', 20, copied('Other words'))
        expect(copied('Other words') in data, 'Ctrl+C while typing did not copy what is typed')
        # Cut, then pasted into the same row: copied again, it is whole. Then the colour, as it is typed.
        send(b'\x18')
        send(b'\x1b[200~Pasted words\x1b[201~')
        send(b'\r')
        del data[:]
        send(b'\x18', 20, copied('Pasted words'))
        expect(copied('Pasted words') in data, 'Ctrl+X on the row did not copy its text')
        del data[:]
        send(b'\x03', 2)
        expect(copied('Pasted words') not in data, 'Ctrl+X left the text it cut')
        send(b'\x1b[<0;27;28M\x1b[<0;27;28m')
        del data[:]
        whole = re.compile(rb'\x1b\]52;c;([A-Za-z0-9+/=]+)\x07')
        send(b'\x03', 20, whole)
        found = whole.search(data)
        colour = base64.b64decode(found.group(1)).decode() if found else None
        expect(colour and re.fullmatch(r'oklch [0-9. ]+', colour), f'Ctrl+C on the colour copied {colour!r}')
        expect(process.poll() is None, 'Ctrl+C left Argand Stage when there was something to copy')
    finally:
        if process.poll() is None:
            os.killpg(process.pid, signal.SIGKILL)
        process.wait()
        os.close(master)
    print('  the value of the row in focus and what is being typed, as the terminal is told to keep them')


def no_sky(line):
    """A line of the desk without the specks and stars of the sky behind it."""
    return ''.join(' ' if speck(c) or c in '\u2726\u22c6\u00b7' else c for c in line)


def desk_value(grid, label, width=46):
    """The value shown on the desk's row of that name: the first word after the label."""
    for line in screen(grid).split('\n'):
        found = re.match(rf'\s*[▸▾]?\s*{re.escape(label)}\s+(\S+)', no_sky(line[:width]))
        if found:
            return found.group(1)
    return None


def desk_track(grid, label, width=46):
    """The track of the desk's row of that name, as drawn: beside its value, or on the line under it."""
    lines = screen(grid).split('\n')
    for y, line in enumerate(lines[:-1]):
        if re.match(rf'\s*[▸▾]?\s*{re.escape(label)}\s+\S', no_sky(line[:width])):
            beside = re.search(r'[━●─‹┄][━●─┄]{10,}›?', line[:width])
            return beside.group(0) if beside else lines[y + 1][:width].strip(' │┃')
    return ''


def check_numbers(work, out):
    """Every number on the desk has a track: pressed, the value goes where it is pressed; dragged, the value follows and
    the whole drag is one step of undo; the arrows step it, ten times as far with Shift and a tenth with Alt; typing
    still works on the same row. The places, the screen's size, a bounded number, the numbers of a list, a wave's, live
    data's and a colour's channels and alpha all slide, and what each slid to is in the saved project."""
    def shot(name):
        return cells(os.path.join(work, f'numbers-{name}.cells'))

    for name in ('80x24', '120x36', '200x56'):
        grid = shot(name)
        expect('{}x{}'.format(*size(grid)) == name, f'the {name} dump is {size(grid)}')
        bar = 36 if name.startswith('80') else 46 if name.startswith('120') else 66
        track = desk_track(grid, 'x', bar + 1)
        # A line of its own under the value, and the value's own line where the desk is wide.
        expect(re.fullmatch(r'━*●─*', track) and len(track) == {36: 31, 46: 41, 66: 22}[bar], f'at {name} x has no track, or not where it was: {track!r}')
        expect(desk_value(grid, 'x', bar + 1) == '17', f'at {name} the value of x is not shown: {desk_value(grid, "x", bar + 1)}')
    for name, want in (('pressed', '25'), ('dragged', '72'), ('undone', '25'), ('redone', '72'), ('stepped', '82'), ('typed', '40')):
        got = desk_value(shot(name), 'width')
        expect(got == want, f'{name}: the width is {got}, not {want}')
    track = desk_track(shot('dragged'), 'width')
    expect(track.index('●') == 30, f'the knob is not where the drag ended: {track!r}')
    # A progress bar's value is out of its maximum, 100: 62 is at cell 25 of 41.
    track = desk_track(shot('120x36'), 'value') or desk_track(shot('typed'), 'value')
    expect(re.fullmatch('━{25}●─{15}', track), f'the value of the bar, 62 of 100, is not shown on its track: {track!r}')
    expect('●' in desk_track(shot('screen'), 'columns') and desk_track(shot('screen'), 'columns').startswith('‹'),
           'the columns of the screen, 4 to 4000, do not slide on from their value: ' + desk_track(shot('screen'), 'columns'))
    doc = project(work)
    expect(doc['viewport'] == {'columns': 106, 'rows': 28}, f'the columns did not slide by ten from 96: {doc["viewport"]}')
    bar, donut, label = element(doc, 'progress1'), element(doc, 'plot1'), element(doc, 'label1')
    expect(bar['width'] == 40 and bar['y'] == 3, f'the typed width and "+3" for y were not set: {bar}')
    keys = bar['motion']['height']['track']['keys']
    expect(len(keys) == 2 and keys[0]['value'] == 1 and keys[1]['value'] > 10, f'a drag of a keyed number while the timeline plays did not set one key: {keys}')
    wave = json.dumps(bar['fields']['value'])
    expect(re.search(r'"phase": ?0\.5\b', wave), f'the phase of the wave did not slide to a half: {wave}')
    for name, want in (('seconds', '2.5'), ('wave', '4.1')):
        expect(re.search(rf'period +{re.escape(want)} s ', screen(shot(name))), f'{name}: the period is not shown as {want} s: {desk_value(shot(name), "period")}')
    expect('periodUs' not in screen(shot('wave')) and 'icrosecond' not in screen(shot('wave')), 'the desk names the period as a program does')
    expect(re.search(r'"periodUs": ?4100000\b', wave), f'an arrow did not step the period of 4 s by a tenth of a second: {wave}')
    expect(donut['fields'].get('holeRatio') == 0.5, f'holeRatio is {donut["fields"].get("holeRatio")}, not 0.5')
    expect(donut['fields'].get('center') == [2, 0], f'the first number of center did not slide to 2: {donut["fields"].get("center")}')
    ink = label['fields']['foreground']
    expect(ink.get('space') == 'oklch' and ink['channels'] == [0.6, 0.2, 250] and ink['alpha'] == 0.5,
           f'the chroma and the alpha of the colour did not slide to 0.2 and 0.5, or the lightness was not typed from its point: {ink}')
    feeds = label.get('data', {}).get('feeds', [])
    expect(len(feeds) == 1 and feeds[0].get('count') == 128, f'the count of the live data did not slide to its end, 128: {feeds}')
    print('  tracks at three sizes; press, drag, one undo a drag, steps and typing; eight kinds of number slid and saved')


def oklch_rgb(lightness, chroma, hue):
    """OKLCH to 8-bit sRGB, clipped: worked out here, not by the SDK."""
    import math
    a, b = chroma * math.cos(math.radians(hue)), chroma * math.sin(math.radians(hue))
    l = (lightness + 0.3963377774 * a + 0.2158037573 * b) ** 3
    m = (lightness - 0.1055613458 * a - 0.0638541728 * b) ** 3
    s = (lightness - 0.0894841775 * a - 1.2914855480 * b) ** 3
    linear = (4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s, -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s,
              -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s)
    return tuple(round(255 * min(1, max(0, 12.92 * v if v <= 0.0031308 else 1.055 * v ** (1 / 2.4) - 0.055))) for v in linear), \
        all(-1e-4 <= v <= 1 + 1e-4 for v in linear)


def picker_value(grid, name):
    """The number the colour picker shows for a channel."""
    for line in screen(grid).split('\n'):
        found = re.search(rf'[\s▸]{re.escape(name)}\s+(-?[0-9.]+)\s', line[1:97])
        if found:
            return float(found.group(1))
    return None


def picker_hex(grid):
    found = re.search(r'\bhex\s+(#[0-9a-f]+)', screen(grid))
    return found.group(1) if found else None


def prepare_colors_idle(work):
    ENV['ARGAND_KIT_SCRIPT_TRACE'] = '1'


def check_colors_idle(work, out):
    """A picker nobody moves draws the same cells while the stage behind it plays. That it computes nothing for them
    is counted by the SDK's own test of its picker (tests/color_picker.c)."""
    def box(name):
        grid = cells(os.path.join(work, f'colors-{name}.cells'))
        return {at: cell for at, cell in grid.items() if 1 <= at[0] < 79 and 2 <= at[1] < 27}
    first, later, moved = box('first'), box('later'), box('moved')
    expect('OKLCH' in screen(cells(os.path.join(work, 'colors-first.cells'))), 'the picker is not open')
    changed = [at for at in first if first[at] != later.get(at)]
    expect(not changed, f'an idle picker drew {len(changed)} cells differently: {changed[:5]}')
    expect(first != moved, 'a step of the chroma drew nothing')
    found = re.search(r'colour picker: (\d+) paints', out)
    expect(found, 'Argand Stage did not say what its picker computed:\n' + out[-2000:])
    paints = int(found.group(1))
    expect(paints >= 2, f'the picker was painted {paints} times, not once for each of the two colours')
    print(f'  the same cells in {paints} paints, and others after a step of the chroma')


def check_colors(work, out):
    """The colour picker: OKLCH first, the field, the tracks, alpha, every space, typing, keeping and putting back."""
    def shot(name):
        return cells(os.path.join(work, f'colors-{name}.cells'))

    def rgb(grid):
        text_value = picker_hex(grid)
        expect(text_value, 'the picker shows no #rrggbb:\n' + screen(grid))
        return tuple(int(text_value[i:i + 2], 16) for i in (1, 3, 5))

    def near(a, b, by=1):
        return all(abs(x - y) <= by for x, y in zip(a, b))

    for name, box in (('open', (1, 79)), ('80x24', (1, 79)), ('200x56', (1, 97))):
        grid = shot(name)
        words = screen(grid)
        for word in ('OKLCH', 'OKLab', 'sRGB', 'linear RGB', 'HSL', 'HSV', 'CMYK', 'story colours', 'lightness', 'chroma', 'hue', 'alpha', 'hex',
                     'now', 'was', 'chroma across, lightness up', 'enter: keep', 'esc: put back'):
            expect(word in words, f'{name}: "{word}" is not drawn whole:\n{words}')
        colours = {cell[1] for at, cell in grid.items() if box[0] <= at[0] < box[1] and cell[0] == 0x2580}
        expect(len(colours) > 150, f'{name}: the field has {len(colours)} colours: it is not drawn in true colour')
        expect('\u2026' not in '\n'.join(line[box[0]:box[1]] for line in words.split('\n')), f'{name}: a line of the picker is cut:\n{words}')

    grid = shot('field')
    light, chroma, hue = (picker_value(grid, k) for k in ('lightness', 'chroma', 'hue'))
    expect((light, chroma) == (0.5, 0.17), f'a press in the middle of the field gives lightness {light} and chroma {chroma}')
    expect(near(rgb(grid), oklch_rgb(light, chroma, hue)[0]), f'the picker shows {picker_hex(grid)} for {light} {chroma} {hue}')
    grid = shot('outside')
    expect(picker_value(grid, 'hue') == 185, f'a press on the hue track gives {picker_value(grid, "hue")}, not 185')
    said = screen(grid)
    expect('outside sRGB, shown as ' + picker_hex(grid) in said and re.search(r'n: take the nearest, #[0-9a-f]{6}', said), 'a colour outside sRGB is not marked:\n' + said)
    grid = shot('nearest')
    light, chroma, hue = (picker_value(grid, k) for k in ('lightness', 'chroma', 'hue'))
    expect('outside sRGB' not in screen(grid) and 0 < chroma < 0.17 and abs(light - 0.5) < 0.01 and abs(hue - 185) < 1 and oklch_rgb(light, chroma - 0.0005, hue)[1],
           f'N did not take the nearest colour a screen shows: {light} {chroma} {hue}')
    grid = shot('alpha')
    expect(picker_value(grid, 'alpha') == 0.51, f'a press on the alpha track gives {picker_value(grid, "alpha")}')
    dragged, undone = shot('dragged'), shot('undone')
    expect(picker_value(dragged, 'chroma') != picker_value(undone, 'chroma') and picker_value(dragged, 'lightness') != picker_value(undone, 'lightness'),
           'the drag in the field did not move both channels')
    expect(near((picker_value(undone, 'chroma'), picker_value(undone, 'lightness')), (chroma, light), 0.0001), 'one undo did not take the whole drag back')
    look = rgb(undone)
    for name, channels in (('oklab', ('lightness', 'a', 'b')), ('srgb', ('red', 'green', 'blue')), ('linear', ('red', 'green', 'blue')),
                           ('hsl', ('hue', 'saturation', 'lightness')), ('hsv', ('hue', 'saturation', 'value')),
                           ('cmyk', ('cyan', 'magenta', 'yellow', 'black')), ('oklch', ('lightness', 'chroma', 'hue'))):
        grid = shot(name)
        for channel in channels + ('alpha',):
            expect(picker_value(grid, channel) is not None, f'{name}: no {channel}:\n' + screen(grid))
        expect(near(rgb(grid), look), f'{name}: the colour changed its look: {picker_hex(grid)}, was {look}')
        expect(picker_value(grid, 'alpha') == 0.51, f'{name}: the alpha was lost')
    expect(picker_value(shot('typed'), 'lightness') == 0.75, f'the typed lightness is {picker_value(shot("typed"), "lightness")}')
    expect(picker_hex(shot('hex')) == '#ff8800' and picker_value(shot('hex'), 'chroma') > 0.15, f'the typed #ff8800 is {picker_hex(shot("hex"))}')
    kept, back = desk_value(shot('kept'), 'foreground'), screen(shot('back'))
    expect('story colours' not in screen(shot('kept')) and 'oklch 0.7' in screen(shot('kept')), f'Enter did not keep it: {kept}')
    expect(picker_hex(shot('stepped')) != '#ff8800', 'the arrows did not move the lightness')
    line = next(x for x in screen(shot('kept')).split('\n') if 'oklch 0.7' in x)[:46]
    expect('story colours' not in back and line in back, f'Escape did not put back {line.strip()}')
    own = shot('own')
    expect(picker_value(own, 'saturation') == 0.5 and picker_value(own, 'hue') == 200, 'a colour written in HSL did not open in HSL:\n' + screen(own))
    expect(near(rgb(shot('own-oklch')), rgb(own)) and picker_value(shot('own-oklch'), 'chroma') is not None, 'O did not take it to OKLCH')
    expect('accent a' in screen(shot('story')) and 'warning' in screen(shot('story')), 'the story colours are not there')
    expect('always 1 here: #rrggbb' in screen(shot('background')), 'the background does not say it has no alpha')
    doc = project(work)
    ink = element(doc, 'label1')['fields']['foreground']
    expect(isinstance(ink, dict) and ink['space'] == 'oklch', f'a story colour is not written in OKLCH: {ink}')
    expect(doc['background'] == '#102030', f'the background is {doc["background"]}')
    print('  the picker at three sizes, the field, the tracks, seven spaces, typing, undo, keeping and putting back')


def check_matches(work, out):
    """Alpha under a #rrggbb colour on the desk, and in the picker the colours that go with one, each one press away."""
    def shot(name):
        return cells(os.path.join(work, f'matches-{name}.cells'))

    def lch(name):
        grid = shot(name)
        got = [picker_value(grid, k) for k in ('lightness', 'chroma', 'hue', 'alpha')]
        expect(None not in got, f'{name}: the picker does not show its channels: {got}\n{screen(grid)}')
        return got

    desk = shot('desk')
    expect(desk_value(desk, 'foreground') == '#3366cc' and desk_value(desk, 'alpha') == '1' and '\u25cf' in desk_track(desk, 'alpha'),
           'a colour written #rrggbb has no alpha with a track under it on the desk:\n' + screen(desk))
    after = shot('desk-alpha')
    alpha = float(desk_value(after, 'alpha'))
    written = desk_value(after, 'foreground')
    expect(0.2 < alpha < 0.8 and written == '#3366cc%02x' % round(alpha * 255), f'alpha {alpha} is written {written}')
    expect('A L L   O P T I O N S' in screen(shot('options')), 'o on a colour row does not open all options:\n' + screen(shot('options')))

    names = ('complement', 'split complement', 'triad', 'neighbours', 'lighter', 'darker', 'text on it')
    brief = ('opposite', 'split', 'triad', 'near', 'light', 'dark', 'text')
    for name, words in (('open', names), ('80x24', names), ('200x56', names), ('cmyk-80x24', names), ('60x20', brief), ('cmyk-60x20', brief)):
        said = screen(shot(name))
        channels = ('cyan', 'magenta', 'yellow', 'black') if name.startswith('cmyk') else ('lightness', 'chroma', 'hue')
        for word in words + channels + ('alpha', 'now', 'was', 'hex'):
            expect(re.search(rf'(?<![a-z]){word}(?![a-z])', said), f'{name}: "{word}" is not drawn whole:\n{said}')
        for channel in channels + ('alpha',):
            expect(picker_value(shot(name), channel) is not None or name.endswith('60x20'), f'{name}: {channel} has no number:\n{said}')
        expect(picker_hex(shot(name)), f'{name}: no #rrggbb:\n{said}')

    light, chroma, hue, solid = lch('open')
    expect(abs(solid - alpha) < 0.01, f'the picker opens with alpha {solid}, the desk has {alpha}')
    for name, turn in (('complement', 180), ('triad', 120)):
        l, c, h, a = lch(name)
        expect(abs(l - light) < 0.003 and abs((h - hue - turn + 180) % 360 - 180) < 0.5 and a == solid and 0 < c <= chroma + 0.001,
               f'the {name} of {light} {chroma} {hue} {solid} is {l} {c} {h} {a}')
        expect(oklch_rgb(l, c - 0.0005, h)[1], f'the {name} {l} {c} {h} is outside what a screen shows')
    darker = lch('darker')
    expect(abs(darker[0] - (light - 0.1)) < 0.003 and darker[3] == solid, f'the darker step of {light} is {darker}')
    expect(lch('text')[3] == 1, 'the text colour is not solid')
    for name in ('open', 'complement', 'triad', 'darker', '80x24', 'cmyk-80x24', '60x20', 'grey'):
        grid = shot(name)
        at = next(((x, y) for (x, y) in grid if chr(grid[(x, y)][0]) == 'A' and chr(grid.get((x + 1, y), (32,))[0]) == 'a' and
                   chr(grid.get((x + 2, y), (65,))[0]) == ' '), None)
        expect(at, f'{name}: no text is shown on the colour:\n{screen(grid)}')
        far = contrast(grid[at][1], grid[at][2])
        said = float(re.search(r'Aa ([0-9.]+)', screen(grid)).group(1))
        expect(far >= 4.5 and abs(far - said) < 0.1, f'{name}: the text stands {far:.2f} to 1 from its ground, and {said} is said')
    expect(lch('undone') == lch('complement'), f'four undos did not go back to the first colour taken: {lch("undone")}')
    story = shot('story')
    expect(picker_value(story, 'alpha') == solid, f'a story colour did not keep the alpha {solid}:\n{screen(story)}')
    grey = screen(shot('grey'))
    expect('a grey goes with every hue' in grey and 'lighter' in grey and 'complement' not in grey, 'a grey is offered a complement:\n' + grey)
    print(f'  alpha {alpha} under #3366cc; the complement, the triad, a darker step and a text colour of it, at five sizes; a grey')


def check_few_colors(work, out):
    """In a terminal of fewer colours Argand Stage says so, and how to get true colour."""
    expect('--color truecolor' in screen(cells(os.path.join(work, 'few-colors.cells'))), 'nothing says that fewer colours are drawn')
def write_screen(work, file, elements, **members):
    """A screen's file beside the session: pieces as given, the rest as a new screen has it."""
    doc = {'schema': 'argand.project.v2', 'name': file, 'viewport': {'columns': 96, 'rows': 28}, 'background': '#0c0d16', 'timeUs': 0,
           'seed': 2030, 'story': 0, 'seconds': 60.0, 'secondsChosen': False, 'commands': [], 'elements': elements, 'timeline': []}
    doc.update(members)
    with open(os.path.join(work, f'{file}.argand.json'), 'w') as f:
        json.dump(doc, f, indent=1)


def label(ident, x, y, words, **members):
    return dict({'id': ident, 'op': 'label', 'name': ident, 'x': x, 'y': y, 'width': len(words), 'height': 1,
                 'fields': {'text': words, 'foreground': '#b7b8d2'}, 'activation': []}, **members)


def last_row(work, name):
    """What the line at the bottom says in a dump."""
    grid = cells(os.path.join(work, f'{name}.cells'))
    return ''.join(' ' if speck(c) else c for c in text(grid, size(grid)[1] - 1)).rstrip(' ·').strip()       # without the stars


def desk_says(work, name, label):
    """The value shown on the desk's row of that name."""
    for line in screen(cells(os.path.join(work, f'{name}.cells'))).split('\n'):
        found = re.match(rf'[^a-z]*{label}\s+(\S+)', no_sky(line[:44]))
        if found:
            return found.group(1)
    return None


def check_off_screen(work, out):
    """A piece nudged or typed past the last column or row stops on it, where it can be seen and taken hold of, and a
    typed place that was held says so."""
    expect(desk_says(work, 'off-right', 'x') == '95', f'seventy steps right took the label to x {desk_says(work, "off-right", "x")}, not the last column, 95')
    expect(desk_says(work, 'off-down', 'y') == '27', f'twenty steps down took the label to y {desk_says(work, "off-down", "y")}, not the last row, 27')
    for name, row, value, said in (('off-typed-x', 'x', '95', 'x is 95, the last column of the screen'), ('off-typed-y', 'y', '27', 'y is 27, the last row of the screen')):
        expect(desk_says(work, name, row) == value and said in last_row(work, name),
               f'{name}: {row} is {desk_says(work, name, row)}, not {value}, and the line at the bottom says: {last_row(work, name)}')
    piece = element(project(work), 'label1')
    expect((piece['x'], piece['y']) == (95, 27), f'the label was saved at {piece["x"]},{piece["y"]}')


def prepare_refusals(work):
    """A button whose rule gives a label a colour that is none, one whose rule the label takes, and a bar keyed from 60 to
    -60 over the 4 seconds: from 2 s on its value is one no bar takes, and the scene's time cannot go there."""
    ink = {state: {'foreground': '#e8e0d0', 'background': '#101820'} for state in ('normal', 'focused', 'engaged')}

    def button(ident, x, field, value):
        return {'id': ident, 'op': 'button', 'name': ident, 'x': x, 'y': 2, 'width': 9, 'height': 1, 'fields': {'label': ident.capitalize(), 'style': ink},
                'data': {'rules': [{'when': 'activated', 'do': 'set', 'target': 'words', 'field': field, 'value': value}]}}

    track = {'keys': [{'atUs': 0, 'value': 60}, {'atUs': 4000000, 'value': -60}]}
    write_screen(work, 'refusals', [
        label('words', 4, 6, 'Harbour lights'), button('paint', 4, 'foreground', 'sea'), button('say', 16, 'text', 'Lantern'),
        {'id': 'bar', 'op': 'progress', 'name': 'bar', 'x': 4, 'y': 9, 'width': 24, 'height': 1,
         'fields': {'value': {'expression': {'round': {'track': track}}}, 'maximum': 100}}], seconds=4.0, secondsChosen=True)


def check_refusals(work, out):
    """What the running screen cannot do is said on the bottom line, in plain words and with its time. A press whose rule
    is refused is told, and the screen goes on. Where the scene's time cannot go on, the timeline's does not either: it
    stands at the last moment the scene reached, and says so again when it is started again. A timed command the scene
    drops is told once, not at every turn of the timeline, and again when the design has changed."""
    def shot(name):
        grid = cells(os.path.join(work, f'refusals-{name}.cells'))
        return re.sub(r'\s+', ' ', ' '.join(''.join(' ' if c in '·∙⋆✦✧' or speck(c) else c for c in text(grid, y)) for y in range(size(grid)[1])))       # without the stars

    expect(re.search(r'At 0\.\d s the screen could not set foreground of words, as a rule of paint says: Invalid color\.', shot('rule')),
           f'a rule the screen could not follow is not told: {last_row(work, "refusals-rule")}')
    expect('Lantern' in shot('on') and 'pause' in shot('on'), 'the screen did not go on after the press it could not follow')
    for name in ('stopped', 'still', 'again'):
        expect(re.search(r'play 2\.00 s of 4 s', shot(name)), f'{name}: the scene stands at 2 s, and the timeline does not')
    told = 'At 2.0 s the screen could not change value of bar: Number out of range. The time stopped there.'
    expect(told in shot('stopped'), f'that the time could not go on is not told: {last_row(work, "refusals-stopped")}')
    expect(told not in shot('still') and told in shot('again'), 'it is told all the time, or not when the time is started again')
    expect('Harbour lights' in shot('home') and 'pause' in shot('home'), 'from the start the screen does not play')
    expect('play 3.75 s of 4 s' in shot('hand') and re.search(r'By 3\.[78] s the screen could not change value of bar', shot('hand')), f'the time set by hand: {last_row(work, "refusals-hand")}')
    expect(desk_says(work, 'refusals-mended', 'value') == '40', f'the value could not be mended: {last_row(work, "refusals-mended")}')
    expect(re.search(r'pause 2\.[5-9]\d s of 4 s', shot('through')), f'mended, the screen does not play past 2 s: {last_row(work, "refusals-through")}')
    run = subprocess.run([STUDIO, '--check-dropped'], cwd=work, env=ENV, capture_output=True, text=True, timeout=patient(60))
    lines = run.stdout.strip().split('\n')
    wanted = ['At 1.0 s the screen could not make timed change 2: Unknown element.', 'At 1.5 s the screen could not change late: The tree\'s root holds one element already; give this one a parent.']
    expect(run.returncode == 0 and lines == [f'turn {turn}: {words}' for turn in (1, 3) for words in wanted], f'of the timed commands the scene dropped is told: {run.stdout}{run.stderr}')


def prepare_many_keys(work):
    keys = [{'atUs': 1000000 + k * 500000, 'value': 20 + k % 7, 'easing': 'smooth'} for k in range(60)]
    write_screen(work, 'many', [label('label1', 20, 12, 'Wanderer', motion={'x': {'track': {'keys': keys}}})])


def check_many_keys(work, out):
    """A number with 60 keys plays and takes two more; the next is refused in plain words; a key there is still set."""
    expect('label1' in screen(cells(os.path.join(work, 'keys-60.cells'))), 'the screen with 60 keys did not open:\n' + screen(cells(os.path.join(work, 'keys-60.cells'))))
    for name in ('keys-61', 'keys-62'):
        expect('$[' not in last_row(work, name) and 'most' not in last_row(work, name), f'{name}: the key was refused: {last_row(work, name)}')
    expect('x has 62 keys, the most it can have.' in last_row(work, 'keys-63'), f'the 63rd key was not refused in plain words: {last_row(work, "keys-63")}')
    keys = element(project(work, 'many.argand.json'), 'label1')['motion']['x']['track']['keys']
    expect(len(keys) == 62, f'{len(keys)} keys were saved, not 62')
    expect(sum(k['value'] == 7 for k in keys) == 1, f'the key under the playhead was not set to 7: {keys[:5]}')


def check_backgrounds(work, out):
    """A background goes beneath what is there, whichever shelf it comes from, in front of an earlier background."""
    for name in ('ground-first', 'ground-second'):
        expect('beneath the other pieces' in last_row(work, name), f'{name}: not said to be placed beneath: {last_row(work, name)}')
    order = [e['id'] for e in project(work)['elements']]
    expect(order == ['backdrop1', 'shade1', 'panel1', 'digits1'], f'from the back to the front the pieces are {order}')


def prepare_full_screen(work):
    write_screen(work, 'full', [label(f'label{k + 1}', 2 + k % 16 * 5, 2 + k // 16, 'last' if k == 255 else '\u00b7') for k in range(256)])


def check_full_screen(work, out):
    """On a screen with 256 pieces a piece placed, one from a pack and a copy are refused in words, and the screen is
    not marked as changed."""
    for name, said in (('full-place', 'Panel was not placed: the screen holds 256 pieces'), ('full-pack', 'was not placed: the screen holds 256 pieces'),
                       ('full-copy', 'label256 was not copied: the screen holds 256 pieces')):
        expect(said in last_row(work, name), f'{name}: the line at the bottom says: {last_row(work, name)}')
        top = text(cells(os.path.join(work, f'{name}.cells')), 1)
        expect('\u25cf' not in top, f'{name}: the screen is marked as changed: {top.strip()}')


def check_using(work, out):
    """Trying the screen out says how to come back at once; Ctrl+S saves there; Escape comes back, after it has closed
    what the screen has open."""
    def mode(name):
        grid = cells(os.path.join(work, f'{name}.cells'))
        return 'using' if ' using' in text(grid, 1) else 'design'

    expect(mode('using-start') == 'using' and 'Escape or F2 comes back to the design' in last_row(work, 'using-start'),
           f'how to come back is not said at once: {mode("using-start")}, {last_row(work, "using-start")}')
    expect(mode('using-saved') == 'using' and 'saved' in last_row(work, 'using-saved').lower(), f'Ctrl+S did not save: {last_row(work, "using-saved")}')
    element(project(work), 'choice1')
    expect(mode('using-left') == 'design' and 'Back to the design' in last_row(work, 'using-left'),
           f'Escape did not come back to the design: {mode("using-left")}, {last_row(work, "using-left")}')
    expect(mode('using-open') == 'using', 'F2 did not go back to using the screen')
    expect(mode('using-closed') == 'using', 'Escape came back to the design while the list was open')
    expect(mode('using-back') == 'design', 'Escape twice more did not come back to the design')


def prepare_layers(work):
    words = ['one', 'two', 'three', 'four', 'five', 'six', 'seven']
    write_screen(work, 'layers', [label(f'piece{k + 1:02d}', 2 + k % 4 * 22, 2 + k // 4 * 2, words[k] if k < 7 else f'nr {k + 1}') for k in range(40)])


def bar_list(work, name):
    """The pieces the list under the bar shows, from the top."""
    rows = [text(cells(os.path.join(work, f'{name}.cells')), y, 0, 56) for y in range(50)]
    at = [y for y, r in enumerate(rows) if 'LAYERS' in unspaced(r)]
    expect(at, f'{name}: there is no list of the pieces:\n' + '\n'.join(rows))
    return [m.group(1) for r in rows[at[0]:] for m in [re.search(r'(piece\d\d)', r)] if m]


def sheet_list(work, name):
    """The pieces the Layers sheet shows, from the top; none where it is closed."""
    grid = cells(os.path.join(work, f'{name}.cells'))
    rows = screen(grid).split('\n')
    if not any('the one in front first' in r for r in rows):
        return []
    return [m.group(1) for r in rows for m in [re.search(r'(piece\d\d\S*) +label +\d+,\d+', r)] if m]


def details_of(work, name):
    """What the details under the bar's tabs are of: the first word under them."""
    return (text(cells(os.path.join(work, f'{name}.cells')), 6, 0, 46).split() or [''])[0]


def check_layers(work, out):
    """The pieces stay in view beside the details of one; the list scrolls to the last; its heading opens all of them;
    Enter goes into one; Escape ends the typing, then closes the sheet, and the selection is as it was."""
    expect(details_of(work, 'layers-details') == 'piece07', f'the details are not of piece07: {details_of(work, "layers-details")}')
    near = bar_list(work, 'layers-details')
    expect('piece07' in near and len(near) >= 6, f'the list beside the details of piece07 shows {near}')
    expect(bar_list(work, 'layers-end')[-1] == 'piece01', f'the wheel does not reach the last piece: {bar_list(work, "layers-end")}')
    every = [f'piece{k:02d}' for k in range(40, 0, -1)]
    expect(sheet_list(work, 'layers-sheet') == every, f'the sheet shows {sheet_list(work, "layers-sheet")}')
    expect(not sheet_list(work, 'layers-enter') and details_of(work, 'layers-enter') == 'piece39', f'Enter did not go into piece39: {details_of(work, "layers-enter")}')
    expect('piece3x' in screen(cells(os.path.join(work, 'layers-typing.cells'))), 'R on the sheet does not name the piece')
    expect(sheet_list(work, 'layers-typed') == every, f'one Escape closed the sheet with the name: {sheet_list(work, "layers-typed")}')
    expect(not sheet_list(work, 'layers-closed') and details_of(work, 'layers-closed') == 'piece39' and 'piece39' in bar_list(work, 'layers-closed'),
           f'the second Escape did not close the sheet alone: {details_of(work, "layers-closed")}')


def prepare_layers_low(work):
    prepare_layers(work)


def check_layers_low(work, out):
    rows = [text(cells(os.path.join(work, 'low-details.cells')), y, 0, 36) for y in range(24)]
    at = [y for y, r in enumerate(rows) if 'LAYERS' in unspaced(r)]
    expect(at and 'piece40' in rows[6] and 'piece40' in rows[at[0] + 1] and 'piece38' in rows[at[0] + 3], 'the list is not under the details at 80x24:\n' + '\n'.join(rows))
    top, end = sheet_list(work, 'low-sheet'), sheet_list(work, 'low-end')
    expect(top and top[0] == 'piece40' and end and end[-1] == 'piece01', f'the sheet at 80x24 goes from {top[:1]} to {end[-1:]}')


def prepare_step_pieces(work):
    prepare_layers(work)


def check_step_pieces(work, out):
    """The keys alone reach every piece and go into its details, to the same row of the next one."""
    for name, piece in (('step-first', 'piece40'), ('step-second', 'piece39'), ('step-around', 'piece01'), ('step-details', 'piece01'),
                        ('step-row', 'piece39'), ('step-out', 'piece39')):
        expect(details_of(work, name) == piece, f'{name}: the details are of {details_of(work, name)}, not {piece}')
    none = [text(cells(os.path.join(work, 'step-none.cells')), y, 0, 56) for y in (4, 6)]
    expect('BUILD' in none[0] and 'DETAILS' in none[0] and 'piece39' not in none[1], 'Escape outside the details did not let go of the selection')
    # Down went from x to y, Alt+Down twice to the same row of piece39, and Right stepped it there twice.
    doc = project(work, 'layers.argand.json')
    expect([element(doc, i)['y'] for i in ('piece01', 'piece40', 'piece39')] == [2, 20, 22],
           f'stepping in the details changed the wrong row: {[(element(doc, i)["x"], element(doc, i)["y"]) for i in ("piece01", "piece40", "piece39")]}')


def prepare_name_piece(work):
    rule = {'when': 'activated', 'source': 'go-button', 'do': 'set', 'target': 'Welcome', 'field': 'text', 'value': 'Welcome'}
    go = {'id': 'go', 'op': 'box', 'name': 'go', 'x': 10, 'y': 8, 'width': 14, 'height': 1, 'fields': {'kind': 'row'}, 'activation': [],
          'parts': [{'op': 'button', 'id': 'go-button', 'parent': 'go', 'label': 'Go'}], 'data': {'rules': [rule]}}
    write_screen(work, 'names', [label('Welcome', 10, 4, 'Welcome'), go])


def check_name_piece(work, out):
    """A piece is named; a rule elsewhere follows; words that say the same stay; what cannot be a name is refused."""
    expect('Big-title' in text(cells(os.path.join(work, 'name-typing.cells')), 6, 0, 56), 'the name is not typed over the heading')
    expect('Welcome is now called Big-title' in last_row(work, 'name-named') and details_of(work, 'name-named') == 'Big-title', f'the piece was not named: {last_row(work, "name-named")}')
    expect('go-up would read as a part of go' in last_row(work, 'name-part') and details_of(work, 'name-part') == 'Big-title', f'a name that reads as a part was taken: {last_row(work, "name-part")}')
    expect('A name is 1 to 47 letters and digits' in last_row(work, 'name-wrong') and details_of(work, 'name-wrong') == 'Big-title', f'! was taken in a name: {last_row(work, "name-wrong")}')
    doc = project(work, 'names.argand.json')
    rule = element(doc, 'go')['data']['rules'][0]
    expect(element(doc, 'Big-title')['fields']['text'] == 'Welcome', f'the words changed with the name: {element(doc, "Big-title")["fields"]}')
    expect(rule['target'] == 'Big-title' and rule['source'] == 'go-button' and rule['value'] == 'Welcome', f'the rule does not follow the name: {rule}')
    expect(element(doc, 'label1')['fields']['text'] == 'Welcome', f'a copy has other words: {element(doc, "label1")["fields"]}')


def check_keying(work, out):
    """K always keys something or says what to choose, and says what it did; the row it works on is marked; a key can be
    taken hold of and removed; a number that is a wave is on the timeline as one; nothing is drawn over the words there."""
    said = lambda name: last_row(work, f'keying-{name}')
    frame = lambda name: cells(os.path.join(work, f'keying-{name}.cells'))
    for name, words in (('none', 'Choose a piece first: K keys where it is'),
                        ('place', 'The place of progress1 is keyed at 0 s. Move the playhead, drag the piece, and it moves there.'),
                        ('row', 'x has a key at 30.5 s, 3 in all.'), ('removed', 'The key of x at 30.5 s is removed, 2 left.'),
                        ('wave-x', 'x moves with keys, not as a wave: K keys it'), ('words', 'filled has no keys: K keys a row with'),
                        ('ease', 'From this key on '), ('deleted', ' at 20 s is removed, 1 left.'),
                        ('wave', 'The timeline is 4 s now, to loop with it.')):
        expect(words in said(name), f'{name}: the line at the bottom says: {said(name)}')
    def marks(name):
        """The rows with the mark down their left side: a cell of the accent colour, which "see all" is written in."""
        grid = frame(name)
        accent = [grid[(text(grid, y, 0, 56).index('see all'), y)][1] for y in range(50) if 'see all' in text(grid, y, 0, 56)]
        return [y for y in range(6, 44) if accent and grid.get((2, y), (0, 0, None))[2] == accent[0]]
    marked = marks('row')
    expect(marked and text(frame('row'), marked[0], 3, 10).strip() == 'x', f'the row of x is not marked as the one in focus: rows {marked}')
    expect(not marks('place'), 'a row is marked with none in focus')
    expect('K removes the key of x at 30.50 s' in screen(frame('row')) and 'K keys x at 30.50 s' in screen(frame('removed')),
           'the timeline does not say what K does to the row in focus')
    ruler = screen(frame('ruler')).split('\n')
    expect(any('30.50 s' in r for r in ruler) and any('\u25bc30s' in r for r in ruler), 'the playhead at 30.5 s stands over the words of the ruler:\n' + '\n'.join(ruler[40:]))
    expect('Choose a piece to see its keys here.' in screen(frame('none')), 'the words of the empty timeline are not whole')
    expect('progress1' in text(frame('deleted'), 6, 0, 56), 'Delete on a key removed the piece')
    row = [r for r in screen(frame('wave')).split('\n') if 'a wave, every 4 s' in r]
    expect(row and 'value' in row[0] and 'keyed yet' not in screen(frame('wave')), 'the wave is not on the timeline')
    motion = element(project(work), 'progress1')['motion']
    times = {name: [k.get('atUs', 0) for k in motion[name]['track']['keys']] for name in ('x', 'y')}
    expect(sorted(len(t) for t in times.values()) in ([1, 1], [1, 2]) and all(t in (0, 20000000) for v in times.values() for t in v),
           f'the keys left are at {times}')


def prepare_lanes_low(work):
    keyed = lambda v: {'track': {'keys': [{'atUs': 0, 'value': v}, {'atUs': 20000000, 'value': v + 3}]}}
    bar = {'id': 'bar', 'op': 'progress', 'name': 'bar', 'x': 4, 'y': 4, 'width': 20, 'height': 1, 'activation': [],
           'fields': {'value': {'expression': keyed(40)}, 'maximum': {'expression': keyed(90)}},
           'motion': {name: keyed(v) for name, v in (('x', 4), ('y', 4), ('width', 20), ('height', 1))}}
    write_screen(work, 'lanes', [bar])


def check_lanes_low(work, out):
    """At 80x24 every lane can be seen: four at a time, and the rest a click or the wheel away."""
    def lanes(name):
        grid = cells(os.path.join(work, f'lanes-{name}.cells'))
        return [w for y in range(17, 22) for w in re.findall(r'\b(x|y|width|height|value|maximum)\b', text(grid, y, 37, 48))]
    ruler = [r for r in screen(cells(os.path.join(work, 'lanes-top.cells'))).split('\n') if '1-4 of 6' in r]
    expect(ruler and '0s' in ruler[0] and '25s' in ruler[0], f'the marks of the ruler stand in its words: {ruler}')
    expect(lanes('top') == ['x', 'y', 'width', 'height'], f'the timeline shows {lanes("top")}')
    expect(lanes('rest') == ['width', 'height', 'value', 'maximum'], f'after the click on the count the timeline shows {lanes("rest")}')
    expect(lanes('back') == lanes('top'), f'the wheel does not go back: {lanes("back")}')


def check_say_it(work, out):
    """Every change to a piece says what it did, in place of the words about the one before; what changes nothing says why."""
    for name, words in (('only', 'label1 is the only piece.'), ('copy', 'label2 is a copy of label1, in front of the others and selected.'),
                        ('back', 'label2 is behind label1 now, 2 of 2 from the front.'), ('last', 'label2 is the back piece already.'),
                        ('front', 'label2 is in front of label1 now, 1 of 2 from the front.'), ('nudge', 'label2 is at '),
                        ('size', 'label2 is 18\u00d72 now.'), ('least', 'label2 cannot be smaller than one cell.'),
                        ('drag', 'label2 is at '), ('handle', 'label2 is 22\u00d72 now.'), ('gone', 'label2 is removed. Ctrl+Z brings it back.'), ('undone', 'Undone.')):
        said = last_row(work, f'say-{name}')
        expect(said.startswith(words), f'{name}: the line at the bottom says: {said}')
    at = [tuple(map(int, re.search(r'at (\d+),(\d+) now', last_row(work, f'say-{n}')).groups())) for n in ('nudge', 'drag')]
    expect(at[1] == (at[0][0] + 6, at[0][1] + 2), f'the place said after a drag of 6,2 went from {at[0]} to {at[1]}')


LONG_NAME = 'a-screen-whose-file-has-a-name-much-longer-than-the-lowest-window-is-wide-from-side-to-side'


def prepare_long_words(work):
    write_screen(work, LONG_NAME, [label('words', 4, 4, 'some words')], name='Long words')


def check_long_words(work, out):
    """At 80x24 a message is there to its last word: one that is a single long name, and one of several sentences."""
    for name, words in (('saved', f'Saved {LONG_NAME}.argand.json'),
                        ('wave', 'x moves with keys, not as a wave: K keys it at the playhead. W is for the numbers further down.')):
        grid = cells(os.path.join(work, f'long-{name}.cells'))
        rows = [text(grid, y, 3).strip() for y in range(20, 24)]
        expect(words.replace(' ', '') in ''.join(rows).replace(' ', ''), f'{name}: the rows at the bottom say: {rows}')
    steps = last_row(work, 'long-steps')
    expect(steps.endswith(' \u00b7 ? help') and len(steps) <= 74, f'the next steps are not whole inside the window: {steps}')


def prepare_colour_story(work):
    write_screen(work, 'story', [label('words', 4, 4, 'some words')])


def check_colour_story(work, out):
    """The colour keys change the screen's file, so they are a change: said, marked, undone and done again with the colours."""
    frame = lambda name: cells(os.path.join(work, f'story-{name}.cells'))
    said = lambda name: last_row(work, f'story-{name}')
    def colour(name):
        grid = frame(name)
        row = next(y for y in range(4, 12) if text(grid, y, 3, 8) == 'words')
        return grid[(3, row)][1]
    two_rows = ' '.join(text(frame('two'), y, 3).strip() for y in (34, 35))
    expect('have the colours of Tidal Glass. The ones already here keep theirs. Ctrl+Z goes back.' in two_rows, f'after 2 the lines say: {two_rows}')
    expect('\u25cf' not in text(frame('before'), 1) and '\u25cf' in text(frame('two'), 1), 'the screen is not marked as changed after 2')
    expect('those of Tidal Glass already' in said('same'), f'after 2 again the line says: {said("same")}')
    was, two, undone, again = (colour(n) for n in ('before', 'two', 'undone', 'redone'))
    expect(was != two and undone == was and again == two, f'the colours of the name are #{was:x}, after 2 #{two:x}, undone #{undone:x}, redone #{again:x}')
    expect(project(work, 'story.argand.json')['story'] == 1, 'the story kept is not the one chosen')
    strip = ' '.join(screen(frame('strip')).split())
    expect('The colours of Tidal Glass. Click one for foreground.' in strip, 'the story\'s colours in the picker do not say what they are')
    expect(re.match(r'foreground is oklch [0-9. ]+ now\. Ctrl\+Z goes back\.', said('picked')), f'after one was kept the line says: {said("picked")}')


def prepare_palettes(work):
    write_screen(work, 'palettes', [label('words', 4, 4, 'some words')])


def check_palettes(work, out):
    """The colour picker's last tab: the stories and the SDK's palettes, a colour of any of them, and a story for the screen."""
    grid = lambda name: cells(os.path.join(work, f'palettes-{name}.cells'))
    said = lambda name: ' '.join(screen(grid(name)).split())
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'palettes', 'argand.json'), encoding='utf-8') as file:
        shipped = json.load(file)
    stories = ('Velvet Circuitry', 'Tidal Glass', 'Copper Causeway', 'Pearl Cascade', 'Ember Hearth', 'Moss Lantern', 'Dusk Orchid', 'Frost Signal', 'Desert Night')
    first = said('open')
    for name in stories + ('Smart Dark', 'the story this screen has', 'The colours of Velvet Circuitry. Click one for foreground.'):
        expect(name in first, f'"{name}" is not in the list:\n{screen(grid("open"))}')
    copper = said('copper')
    expect('The colours of Copper Causeway.' in copper and 'u: give the screen this story' in copper, f'two down is not shown: {copper}')
    paper = lambda name: {cell[2] for cell in grid(name).values()}
    expect(0xb5653a in paper('copper') and 0xe7c88f in paper('copper'), 'the accents of Copper Causeway are not drawn')
    expect(grid('open')[(40, 3)] == grid('copper')[(40, 3)], 'looking at a story changed the sheet')
    expect('have the colours of Copper Causeway.' in said('given') and 'the story this screen has' in said('given'), f'u did not give the story: {said("given")}')
    expect(grid('given')[(40, 3)] != grid('open')[(40, 3)], 'Argand Stage does not have the story it was given')
    expect('story colours' not in said('back') and grid('back')[(3, 1)][1] == grid('open')[(3, 1)][1], 'Escape did not put the story back')
    last = shipped[-1]
    for name in ('last', 'taken', '80x24', '200x56', '60x20'):
        text_value = said(name)
        for word in last['colors'] + ['ground', last['name']]:
            expect(word in text_value, f'{name}: "{word}" of the last palette is not drawn whole:\n{screen(grid(name))}')
    expect(f'{len(stories) + len(shipped)} of {len(stories) + len(shipped)}' in said('60x20'), 'a narrow window does not say which palette of how many it is')
    expect('not a story a screen can have' in said('refused'), f'a palette given as a story: {last_row(work, "palettes-refused")}')
    expect(picker_hex(grid('taken')) == last['colors'][1], f'the second colour of {last["name"]} is {last["colors"][1]}, taken was {picker_hex(grid("taken"))}')
    expect('The colours of Tidal Glass.' in said('clicked'), f'a click on a story does not show it: {said("clicked")}')
    expect(re.search(r'foreground is oklch [0-9. ]+ now', said('kept')), f'after one was kept the line says: {last_row(work, "palettes-kept")}')
    doc = project(work, 'palettes.argand.json')
    ink = element(doc, 'words')['fields']['foreground']
    expect(doc['story'] == 0 and isinstance(ink, dict) and ink['space'] == 'oklch', f'story {doc["story"]}, foreground {ink}')
    expect(all(abs(x - y) <= 1 for x, y in zip(oklch_rgb(*ink['channels'][:3])[0], (0x59, 0xb8, 0xb0))), f'accent b of Tidal Glass is #59b8b0, the file has {ink}')
    print(f'  {len(stories)} stories and {len(shipped)} palettes; a story looked at, given and put back; a colour of two palettes; four sizes')


def check_next_steps(work, out):
    """The line at the bottom follows what is selected and what is being done, and is whole at its end."""
    for name, wanted in (('none', '/ finds a component to place'), ('find', 'enter places the first one found'), ('piece', 'k keys where it is'),
                         ('number', 'left and right step it'), ('typing', 'enter keeps what you typed'), ('colour', 'type a colour, as #8fd7e5'),
                         ('left', 'click a piece to select it'), ('code', 'escape closes the code')):
        said = last_row(work, f'steps-{name}')
        expect(wanted in said and len(said) <= 114, f'{name}: the line at the bottom says: {said}')
        expect(said.endswith('? help') == (name not in ('find', 'typing')), f'{name}: the line at the bottom says: {said}')
    # What Escape does next is always there, and is what the list in escape.c says of the state.
    for name, wanted in (('none', None), ('find', 'escape clears it'), ('piece', 'escape lets it go'), ('number', 'escape goes back to the piece'), ('typing', 'escape leaves it as it was'),
                         ('colour', 'escape goes back to the piece'), ('left', None), ('code', 'escape closes the code')):
        said = last_row(work, f'steps-{name}')
        expect(wanted in said if wanted else 'escape' not in said, f'{name}: the line at the bottom does not say what Escape does: {said}')


def prepare_named_numbers(work):
    glow = {'id': 'glow', 'op': 'shade', 'name': 'glow', 'x': 4, 'y': 2, 'width': 40, 'height': 10, 'activation': [],
            'fields': {'shader': {'source': 'void mainImage(out vec4 c, in vec2 at) { c = vec4(1.0); }',
                                  'values': {'level': 0.5, 'tint': [1, 0.25, 0.2]}}}}
    write_screen(work, 'named_numbers', [glow])


def check_named_numbers(work, out):
    """The numbers of a shader by name are typed on one row, as "level 0.5, tint 1 0.25 0.2". What is written down is the
    same on every computer, so no graphics processor draws the shader, which is white, where one is."""
    def row(name):
        lines = [no_sky(line[:46]) for line in screen(cells(os.path.join(work, f'named_numbers-{name}.cells'))).split('\n')]
        at = next((i for i, line in enumerate(lines) if re.match(r'\s*values\s', line)), None)
        expect(at is not None, f'{name}: no row of the values:\n' + '\n'.join(lines))
        return ' '.join(' '.join(lines[at:at + 2]).split())

    expect('level 0.5, tint 1 0.25 0.2' in row('open'), f'the row shows {row("open")!r}')
    expect('level 0.75, steps 3' in row('typed'), f'after typing it shows {row("typed")!r}')
    for name in ('wordy', 'twice', 'empty-name'):
        expect('each name once: level 0.5, tint 1 0.3 0.2.' in last_row(work, f'named_numbers-{name}'), f'{name} was not refused: {last_row(work, "named_numbers-" + name)}')
    expect('level 0.75, steps 3' in row('kept'), f'after what was refused it shows {row("kept")!r}')
    values = project(work, 'named_numbers.argand.json')['elements'][0]['fields']['shader']['values']
    expect(values == {'level': 0.75, 'steps': 3, 'tint': [1, 0, 0.5]}, f'the saved screen holds {values}')
    studio(work, ['named_numbers.argand.json', '--scene-dump', 'shader.cells', '--scene-seconds', '0.5'], 'the shader, written down')
    for name in ('shader.cells', 'named_numbers-open.cells'):
        white = sum(background == 0xffffff for _, _, background in cells(os.path.join(work, name)).values())
        expect(white < 40, f'{name}: the graphics processor drew {white} cells')


def prepare_unsaved(work):
    """The program the session imports, beside it."""
    shutil.copy(os.path.join(fixtures(HERE), 'hello.py'), os.path.join(work, 'hello.py'))


def check_unsaved(work, out):
    """Work that is not saved is asked about before it is put away: a sample, an import typed or dropped, a library
    screen opened, shared or restored, and leaving Argand Stage (from the sheet of all options too) each ask once the
    screen was changed, and each answer does what it says, clicked or keyed. A click beside the question and Ctrl+Q
    do not answer it. Nothing is asked over a screen just saved or a program just imported, and an Argand Stage with nothing
    changed leaves at once."""
    def shot(name):
        return cells(os.path.join(work, f'unsaved-{name}.cells'))

    def bar(name):
        # The sky's stars share the row: read the words alone.
        return ''.join(' ' if (speck(c) or c in '·.+*⋆✦✧') else c for c in text(shot(name), 1)) + ' '

    def status(name):
        grid = shot(name)
        return text(grid, size(grid)[1] - 1)

    def asked(name, screen_name, what, leaving=False, kept=False, under=None):
        s = screen(shot(name))
        expect('U N S A V E D   C H A N G E S' in s, f'{name}: nothing was asked')
        expect(f'{screen_name} has changes that are not saved.' in s and what in s, f'{name}: the question does not say what is lost and why')
        rows = ((('save, then leave', 'leave without saving') if leaving else ('save, then go on', 'go on without saving')) + ('stay',))
        notes, keys = ('keeps it in the library first' if kept else 'asks its name, keeps it in the library', 'the changes are lost', 'nothing is put away'), ('s', 'd', 'esc')
        for row, note, key in zip(rows, notes, keys):
            expect(re.search(rf'│\s+{re.escape(row)}\s+{re.escape(note)}\s+{re.escape(key)}\s+│', s), f'{name}: no answer "{row}" with what it does and its key')
        if under:
            expect(under in s, f'{name}: {under} is not under the question')
        else:
            expect(f' {screen_name} ●' in bar(name), f'{name}: the screen behind the question is not the changed one: {bar(name).strip()}')

    def quiet(name, screen_name, changed):
        s = screen(shot(name))
        expect('U N S A V E D' not in s, f'{name}: the question is on the screen')
        expect((f' {screen_name} ●' in bar(name)) if changed else (f' {screen_name} ' in bar(name) and '●' not in bar(name)),
               f'{name}: the top bar does not show {screen_name} {"changed" if changed else "with nothing to save"}: {bar(name).strip()}')

    def ops(name):
        return [e['op'] for e in project(work, name)['elements']]

    # Nothing changed since the save: the sample opens at once.
    quiet('clean', 'Operations', False)
    quiet('edited', 'Operations', True)
    # A sample: asked over the list it was chosen from, which is there again when the answer is to stay.
    asked('asked', 'Operations', 'Opening a sample puts this screen away.', under='S A M P L E S')
    # A click beside the question and Ctrl+Q are not answers.
    asked('still', 'Operations', 'Opening a sample puts this screen away.', under='S A M P L E S')
    expect('S A M P L E S' in screen(shot('list')) and 'U N S A V E D' not in screen(shot('list')), 'staying did not go back to the list of samples')
    quiet('stayed', 'Operations', True)
    expect('Stayed. Nothing was put away' in status('stayed'), f'staying does not say so: {status("stayed").strip()}')
    # A program's path dropped on the desk: asked, and staying leaves the screen as it was.
    asked('drop-asked', 'Operations', 'Importing a program puts this screen away.')
    quiet('drop-stayed', 'Operations', True)
    expect('hello.py' not in status('drop-stayed'), f'the dropped program was read although the answer was to stay: {status("drop-stayed").strip()}')
    # An import from the sheet: asked over the sheet; a click on "go on without saving" reads the program and the
    # sheet lists what it read.
    asked('import-asked', 'Operations', 'Importing a program puts this screen away.')
    s = screen(shot('imported'))
    expect('U N S A V E D' not in s and 'W H A T   I T   R E A D' in s and 'hello.py (Python): 7 scene commands read; 1 piece.' in s,
           'going on without saving did not import the program into the sheet')
    expect(' hello ' in bar('imported'), f'the imported program is not the open screen: {bar("imported").strip()}')
    # A program just imported holds nothing of the person's: a sample over it opens at once.
    quiet('after-import', 'Sign up', False)
    # Ctrl+Q from the sheet of all options: asked over it, and staying leaves the sheet open.
    asked('options-asked', 'Sign up', 'Leaving Argand Stage now loses them.', leaving=True)
    expect('A L L   O P T I O N S' in screen(shot('options-asked')), 'the sheet of all options is not under the question')
    quiet('options-stayed', 'Sign up', True)
    expect('A L L   O P T I O N S' in screen(shot('options-stayed')), 'staying closed the sheet of all options')
    # A library screen: saving first asks the changed screen's name, keeps it, then opens the other.
    asked('library-asked', 'Sign up', 'Opening another screen puts this one away.')
    expect('S A V E ' in screen(shot('library-named')) and 'Sign up' in screen(shot('library-named')), 'saving a screen with no file did not ask its name')
    quiet('library-saved', 'Untitled', False)
    expect('Opened Untitled from the library.' in status('library-saved'), f'the library screen was not opened: {status("library-saved").strip()}')
    expect('S A V E ' not in screen(shot('library-saved')) and 'U N S A V E D' not in screen(shot('library-saved')), 'the sheet or the question is still open')
    # Sharing another library screen opens it: asked, and staying shares nothing.
    asked('share-asked', 'Untitled', 'Sharing another screen opens it and puts this one away.', kept=True)
    expect(not os.path.exists(os.path.join(library(work), 'shared')), 'a screen was prepared for the Gallery although the answer was to stay')
    # An earlier version: going on without saving restores it, and the changes to the open screen were not kept.
    asked('restore-asked', 'Untitled', 'Restoring an earlier version puts this one away.', kept=True)
    quiet('restored', 'Sign up', False)
    expect('is back as it was at' in status('restored'), f'the earlier version was not restored: {status("restored").strip()}')
    expect(ops('untitled.argand.json') == ['label'], f'changes that were not to be saved are in the library: {ops("untitled.argand.json")}')
    # The restored screen is another one, for which nothing was decided about the Gallery: the open screen's answer (no)
    # is not given to it, and the restore asks nothing.
    expect(project(work, 'untitled.argand.json').get('gallery', {}).get('share') == 'no', 'the answer no was not kept with its screen')
    expect('gallery' not in project(work, 'sign-up.argand.json'), 'a restored screen took the open screen\'s answer about the Gallery')
    expect('public Gallery?' not in screen(shot('restored')), 'a restore asked about the Gallery')
    # Leaving: asked, staying stays, and saving first leaves with the work in the library.
    asked('quit-asked', 'Sign up', 'Leaving Argand Stage now loses them.', leaving=True, kept=True)
    quiet('quit-stayed', 'Sign up', True)
    expect(not os.path.exists(os.path.join(work, 'unsaved-after-quit.cells')), 'Argand Stage did not leave after saving')
    saved = ops('sign-up.argand.json')
    expect(saved.count('button') == 4, f'the screen saved on the way out does not hold both placed buttons beside its own two: {saved}')
    # Sign up had one version, and that one was restored: its file is the same byte for byte, so the history has a
    # restore only when the minute in the library's list has changed, and then nothing but that list.
    messages = []
    for line in git(work, 'log', '--format=%h %s').strip().split('\n'):
        commit, message = line.split(' ', 1)
        if message.startswith('Restore '):
            changed = git(work, 'show', '--format=', '--name-only', commit).split()
            expect(changed == ['index.json'], f'restoring the version that was there changed {changed}')
        else:
            messages.append(message)
    expect(messages == ['Save Sign up', 'Save Sign up', 'Keep out of the Gallery Untitled', 'Save Untitled'],
           f'the library history is not the saves and answers that were asked for: {messages}')
    expect(not git(work, 'status', '--porcelain').strip(), 'the library has uncommitted changes')
    print('  asked before a sample, an import (typed and dropped), a library screen (opened, shared, restored) and leaving; each answer did what it says')

    def session(name, lines):
        script = os.path.join(work, name + '.script')
        with open(script, 'w') as f:
            f.write('\n'.join(lines) + '\n')
        studio(work, ['--size', '120x36', '--script', script], name)

    # With nothing changed Argand Stage leaves at once.
    session('leave-clean', ['wait 300', 'key q ctrl', 'wait 400', 'dump unsaved-leave-clean.cells'])
    expect(not os.path.exists(os.path.join(work, 'unsaved-leave-clean.cells')), 'Ctrl+Q with nothing changed did not leave at once')
    # Ctrl+C asks too; leaving without saving leaves, and nothing reaches the library.
    session('leave-changed', ['wait 300', 'key /', 'text Rule', 'key enter', 'wait 300', 'key escape', 'key escape', 'key c ctrl', 'wait 300',
                              'dump unsaved-leave-asked.cells', 'key d', 'wait 500', 'dump unsaved-leave-left.cells'])
    asked('leave-asked', 'Untitled', 'Leaving Argand Stage now loses them.', leaving=True)
    expect(not os.path.exists(os.path.join(work, 'unsaved-leave-left.cells')), 'leaving without saving did not leave')
    expect(git(work, 'log', '--format=%s').strip().split('\n') == messages and not git(work, 'status', '--porcelain').strip(),
           'leaving without saving wrote to the library')
    print('  nothing changed: left at once; Ctrl+C with changes: asked, and leaving without saving wrote nothing')


SAVE_WORDS = r'not saved yet|changes not saved|could not save|saved \d\d:\d\d:\d\d|saved'


def save_word(grid, what):
    """What the top bar says about saving, beside the name or under it, read against its ground."""
    for y in (1, 2):
        found = re.search(SAVE_WORDS, text(grid, y))
        if found:
            for x in range(found.start(), found.end()):
                if found.group()[x - found.start()] != ' ':
                    against = contrast(*grid[(x, y)][1:])
                    expect(against >= 4.5, f'{what}: "{found.group()}" has a contrast of {against:.1f} to 1')
            return found.group()
    raise Failure(f'{what}: the top bar does not say whether the screen is saved: {text(grid, 1).strip()}')


def save_button(grid):
    """The ground of the Save button: another one while it answers a save."""
    at = text(grid, 1).rindex(' save ') + 1
    return grid[(at, 1)][2]


def check_save_sheet(work, out):
    """Saving a screen that was never saved asks its name in a sheet: the name selected, so typing replaces it, where it
    is kept, and one row about the Gallery. Escape saves nothing, and a name that cannot be one is refused there with the
    reason. Every save after that writes at once and shows: the words by the name give its time, the button lights.
    "save as" makes a copy and leaves the first as it was. A file given on the command line is saved where it is, an
    answer about the Gallery is changed on the desk, and a save that cannot be written says why in the sheet."""
    def shot(name):
        return cells(os.path.join(work, f'save-{name}.cells'))

    def sheet(grid, title='S A V E'):
        return re.search(rf'│ +{title} ', screen(grid)) is not None

    def saved_files(where=library(work)):
        return sorted(f for f in os.listdir(where) if f.endswith('.argand.json')) if os.path.isdir(where) else []

    expect(save_word(shot('new'), 'a new screen') == 'not saved yet', 'a new screen does not say that it is not saved')
    asked = shot('asked')
    s = screen(asked)
    expect(sheet(asked), 'the Save button did not open the sheet')
    # A long path goes on in the row below.
    rows = s.split('\n')
    at = next((y for y, row in enumerate(rows) if 'kept in' in row), None)
    expect(at is not None, f'the sheet does not say where the screen is kept:\n{s}')
    place = rows[at].split('kept in')[1].split('│')[0].strip() + rows[at + 1].split('│')[1].strip()
    expect('argand/studio/screens' in place, f'the sheet does not name the folder: {place}')
    for words in ('Show it in the public Gallery?', 'Cancel', 'enter saves', 'escape cancels'):
        expect(words in s.replace('\n', ''), f'the sheet does not say "{words}":\n{s}')
    expect(re.search('● decide later +○ yes +○ no', s), 'the sheet does not offer the three answers with "decide later" chosen')
    # The name there is selected: its letters stand on another ground than the rest of the field.
    row = next(y for y in range(36) if re.search('│ +name +Untitled', text(asked, y)))
    at = text(asked, row).index('Untitled', 30)
    expect(asked[(at, row)][2] != asked[(at + 12, row)][2], 'the old name is not selected')
    typed = text(shot('typed'), row)
    expect('Never kept' in typed and 'Untitled' not in typed, f'typing did not replace the old name: {typed.strip()}')
    cancelled = shot('cancelled')
    expect(not sheet(cancelled) and save_word(cancelled, 'cancelled') == 'not saved yet' and ' Untitled ●' in text(cancelled, 1),
           'Escape did not close the sheet with nothing saved')
    for name, reason in (('empty', 'It needs a name.'), ('spaces', 'A name needs more than spaces.'), ('slash', 'A name cannot hold a slash.'),
                         ('long', 'That name is too long. Make it shorter.')):
        expect(sheet(shot(name)) and reason in screen(shot(name)), f'{name}: the sheet did not refuse it with "{reason}"')
    # Kept, trimmed, and said so: the time by the name, and the button lit for a moment.
    kept, later = shot('kept'), shot('later')
    expect(not sheet(kept) and ' Harbour lights ' in text(kept, 1) and '●' not in text(kept, 1), 'the screen was not saved under its new name')
    expect(re.fullmatch(r'saved \d\d:\d\d:\d\d', save_word(kept, 'saved')), 'a save does not show its time')
    expect(save_button(kept) != save_button(later), 'the Save button did not light for the save')
    expect(save_word(shot('changed'), 'changed') == 'changes not saved' and ' Harbour lights ●' in text(shot('changed'), 1),
           'a change after the save is not said')
    again = shot('again')
    expect(not sheet(again) and 'Gallery?' not in screen(again), 'a screen with a file was asked about again')
    expect(save_word(again, 'saved again').startswith('saved ') and save_button(again) != save_button(later), 'the second save did not show')
    # A copy: its own file and name, the first file as its last save left it.
    copy = shot('copy')
    expect(sheet(copy, 'S A V E   A S') and 'Harbour lights' in screen(copy), '"save as" did not open the sheet')
    expect(' Second harbour ' in text(shot('copied'), 1) and not sheet(shot('copied')), 'the copy is not the open screen')
    expect(not sheet(shot('last')) and 'Gallery?' not in screen(shot('last')), 'the copy was asked about again')
    expect(saved_files() == ['harbour-lights.argand.json', 'second-harbour.argand.json'], f'the library holds {saved_files()}')
    expect([project(work, f)['name'] for f in saved_files()] == ['Harbour lights', 'Second harbour'], 'the two screens do not have their own names')
    expect(not any('gallery' in project(work, f) for f in saved_files()), 'an answer about the Gallery was kept although none was given')
    messages = git(work, 'log', '--format=%s').strip().split('\n')
    expect(messages == ['Save Second harbour', 'Save Harbour lights', 'Save Harbour lights'], f'the library history: {messages}')
    print('  the sheet refused four names, Escape saved nothing, three saves and a copy each showed')

    def session(name, lines, args=(), shelf='data'):
        script = os.path.join(work, name + '.script')
        with open(script, 'w') as f:
            f.write('\n'.join(lines) + '\n')
        run = subprocess.run([STUDIO, '--size', '120x36', '--script', script] + list(args), cwd=work, env=dict(ENV, XDG_DATA_HOME=os.path.join(work, shelf)),
                             capture_output=True, text=True, timeout=patient(600))
        expect(run.returncode == 0, f'{name}: Argand Stage exited with {run.returncode}:\n{run.stdout}{run.stderr}')
        return os.path.join(work, shelf, 'argand', 'studio', 'screens')

    # What is being typed is kept first, whatever it is; the words are read in every story a person can pick.
    place = ['wait 300', 'key /', 'text Label', 'key enter', 'wait 300', 'key escape', 'key escape']
    stories = [step for k in '1234' for step in (f'key {k}', 'wait 900', f'dump save-story-{k}.cells')]
    typing = place + stories + FIRST_SAVE + ['click-on 60 s', 'key 7', 'key s ctrl', 'wait 300', 'dump save-length.cells']
    shelf = session('typing', typing, shelf='typing')
    for k in '1234':
        expect(save_word(shot(f'story-{k}'), f'story {k}') == 'not saved yet', f'story {k}: the words are not there')
    expect(project(shelf)['seconds'] == 7, f'the length being typed was not kept by Ctrl+S: {project(shelf)["seconds"]}')
    # The answer about the Gallery is changed on the desk, and kept by the next save.
    shelf = session('answer', place + FIRST_SAVE + ['click-on DETAILS', 'wait 200', 'wheel 20 20 12', 'wait 200', 'click-on decide later', 'wait 300', 'key down', 'key enter', 'wait 300', 'key z ctrl', 'wait 200',
                                                    'key s ctrl', 'wait 300', 'dump save-answer.cells'], shelf='answer')
    expect(project(shelf).get('gallery', {}).get('share') == 'yes', f'the answer given on the desk was not kept: {project(shelf).get("gallery")}')
    # A file named on the command line: saved there at once, with the same words, and "save as" keeps a copy in the library.
    given = os.path.join(work, 'given.argand.json')
    shutil.copy(os.path.join(shelf, 'untitled.argand.json'), given)
    shelf = session('given', ['wait 300', 'dump save-given-opened.cells', 'key /', 'text Button', 'key enter', 'wait 300', 'key s ctrl', 'wait 300',
                              'dump save-given.cells', 'key escape', 'key escape', 'key m', 'wait 300', 'click-on save as', 'wait 300', 'text Kept here',
                              'key enter', 'wait 300', 'dump save-given-copied.cells'], [given], shelf='given')
    expect(save_word(shot('given-opened'), 'a file opened') == 'saved', 'a file just opened does not read as saved')
    expect(not sheet(shot('given')) and re.fullmatch(r'saved \d\d:\d\d:\d\d', save_word(shot('given'), 'a file saved')), 'saving a given file does not show')
    with open(given) as f:
        expect([e['op'] for e in json.load(f)['elements']][-1] == 'button', 'the given file was not written')
    expect(saved_files(shelf) == ['kept-here.argand.json'] and ' Kept here ' in text(shot('given-copied'), 1), f'"save as" did not keep a copy in the library: {saved_files(shelf)}')
    # "Save, then go on" for a screen with no file: the sheet over the question, Escape back to it, and saving goes on.
    shelf = session('leaving', place + ['key o ctrl', 'wait 300', 'key enter', 'wait 300', 'key s', 'wait 300', 'dump save-leave-named.cells', 'key escape', 'wait 300',
                                        'dump save-leave-back.cells', 'key s', 'wait 300', 'text Put away', 'key enter', 'wait 500', 'dump save-leave-gone.cells'], shelf='leaving')
    expect(sheet(shot('leave-named')), 'going on with a screen that has no file did not ask its name')
    expect('U N S A V E D' in screen(shot('leave-back')) and not sheet(shot('leave-back')), 'Escape in the sheet did not go back to the question')
    expect(saved_files(shelf) == ['put-away.argand.json'] and ' Operations ' in text(shot('leave-gone'), 1), f'it was not saved and then left: {saved_files(shelf)}')
    # A library that cannot be made: the sheet stays, with the reason, and the words say it.
    with open(os.path.join(work, 'blocked'), 'w') as f:
        f.write('a file where the library would be\n')
    session('refused', place + ['key s ctrl', 'wait 300', 'text Refused', 'key enter', 'wait 300', 'dump save-refused.cells', 'key escape', 'wait 300', 'dump save-refused-after.cells'],
            ['--library', os.path.join(work, 'blocked', 'screens')])
    expect(sheet(shot('refused')) and 'Could not create the library' in screen(shot('refused')), 'a save that failed did not say why in the sheet')
    expect(save_word(shot('refused-after'), 'after a failure') == 'could not save' and ' Untitled ●' in text(shot('refused-after'), 1),
           'a save that failed is not said, or left its name behind')
    print('  a length being typed, a given file, an answer on the desk, the question before leaving and a library that cannot be made')


def check_screen_name(work, out):
    """The screen's name is edited where it stands at the top, and in the first row of the screen's own tab, which Argand
    Stage opens on. Saving a renamed screen moves its file in a commit of its own, so that the history goes back through
    the old name and an earlier version is restored from there; the library lists one screen, and a name another screen
    has never takes that screen's file."""
    def shot(name):
        return cells(os.path.join(work, f'name-{name}.cells'))

    def called(name, want):
        row = ''.join(' ' if speck(c) else c for c in text(shot(name), 1))
        expect(f' {want} ' in row, f'{name}: the top bar does not call the screen {want}: {row.strip()}')

    def status(name):
        return text(shot(name), 35)

    def typed(name):
        return text(shot(name), 2, 16, 70).strip(' ▏')

    opened = [text(shot('opened'), y, 0, 47) for y in range(36)]
    rows = [line.split()[0] for line in opened if re.match(r' {2,4}[a-z]+ {3,}\S', line)]
    expect(rows[0] == 'name' and 'Untitled' in next(line for line in opened if re.match(' {2,4}name ', line)) and 'type to filter' not in '\n'.join(opened),
           f'Argand Stage does not open on the screen\'s own tab with its name first: {rows}')
    expect(re.match(r'\W*BUILD +DETAILS +PLACED +SCREENS +WHEN\W*$', opened[4]) and re.match(r'\W*Untitled\W+the screen\W*$', opened[6]), f'the tab does not say what its details are of: {opened[4:7]}')
    expect(typed('editing') == 'Untitled', f'a click on the name does not edit it: {typed("editing")}')
    row = shot('editing')
    expect(row[(21, 2)][2] != row[(40, 2)][2], 'the old name is not selected')
    called('left', 'Untitled')
    for name, reason in (('empty', 'It needs a name.'), ('long', 'That name is too long.')):
        expect(reason in status(name) and 'It is still called Untitled.' in status(name), f'{name}: not refused with "{reason}": {status(name).strip()}')
        called(name, 'Untitled')
    expect(typed('long').endswith('once more'), f'the refused name is not there to be changed: {typed("long")}')
    called('kept', 'Harbour lights')
    called('row', 'Harbour master')
    called('moved', 'Harbour master')
    expect('It was called Harbour lights' in status('moved'), f'the save does not say that it was renamed: {status("moved").strip()}')
    called('elsewhere', 'Quay')
    called('undone', 'Harbour master')
    # Ctrl+S from the middle of a name, with the screen in use: kept and saved.
    called('using', 'Pier')
    expect(save_word(shot('using'), 'using').startswith('saved '), 'Ctrl+S did not save the name being typed')
    # An earlier version, from when the file had its first name: the screen as it was then, under the name it has now.
    history = [line.split('│')[-2] for line in screen(shot('history')).split('\n') if re.search(r'[0-9a-f]{7} +\d{4}-', line)]
    asked = [re.sub(r'.*\d\d:\d\d +', '', line).strip().rstrip('…') for line in history]
    whole = ['Save Pier', 'Rename Harbour master to Pier', 'Save Harbour master', 'Rename Harbour lights to Harbour master', 'Save Harbour lights']
    expect(len(asked) == 5 and all(full.startswith(shown) for shown, full in zip(asked, whole)), f'the history does not go back through the old names: {asked}')
    called('restored', 'Pier')
    expect('is back as it was at' in status('restored'), f'the version from before the rename was not restored: {status("restored").strip()}')
    files = sorted(f for f in os.listdir(library(work)) if f.endswith('.argand.json'))
    expect(files == ['pier.argand.json'], f'an old name was left beside the new one: {files}')
    doc = project(work, 'pier.argand.json')
    expect(doc['name'] == 'Pier' and [e['op'] for e in doc['elements']] == ['label'], f'not the first version under its name now: {doc["name"]}')
    with open(os.path.join(library(work), 'index.json')) as f:
        expect([(e['file'], e['name']) for e in json.load(f)] == [('pier.argand.json', 'Pier')], 'the index lists more than the one screen')
    moved = git(work, 'show', '--format=', '--name-status', '-M100%', git(work, 'log', '--format=%h', '--grep=Rename Harbour lights').strip()).split('\n')
    expect('R100\tharbour-lights.argand.json\tharbour-master.argand.json' in moved, f'the rename is not a rename alone: {moved}')
    followed = git(work, 'log', '--follow', '--format=%s', '--', 'pier.argand.json').strip().split('\n')
    expect(followed[-1] == 'Save Harbour lights' and len(followed) == 6, f'git does not follow the file through its names: {followed}')
    expect(not git(work, 'status', '--porcelain').strip(), 'the library has uncommitted changes')
    print('  ' + ' / '.join(reversed(followed)))

    # A second screen renamed to the first one's name goes beside it, numbered; renamed back and forth it leaves nothing.
    first = open(os.path.join(library(work), 'pier.argand.json')).read()
    script = os.path.join(work, 'taken.script')
    with open(script, 'w') as f:
        f.write('\n'.join(['wait 300', 'key /', 'text Rule', 'key enter', 'wait 300', 'key escape'] + FIRST_SAVE +
                          ['click-on @top=1 Untitled', 'wait 200', 'text Pier', 'key enter', 'key s ctrl', 'wait 300', 'key s ctrl', 'wait 300', 'dump name-taken.cells']) + '\n')
    studio(work, ['--size', '120x36', '--script', script], 'a name that is taken')
    files = sorted(f for f in os.listdir(library(work)) if f.endswith('.argand.json'))
    expect(files == ['pier-2.argand.json', 'pier.argand.json'], f'the second screen of that name is not beside the first: {files}')
    with open(os.path.join(library(work), 'pier.argand.json')) as f:
        expect(f.read() == first, 'the renamed screen took the other one\'s file')
    expect([e['op'] for e in project(work, 'pier-2.argand.json')['elements']] == ['rule'], 'the second file is not the second screen')
    print('  a second screen of that name: ' + ', '.join(files))


def check_nothing_lost(work, out):
    """Nothing a person made goes without a word. An export where something is already asks first, and what was changed
    there is replaced only when that is the answer. The library shows every screen of its folder, however many, and when
    its list is damaged, lost, or names a file that is gone; deleting one asks, and the Git history keeps it. A design
    file opens from the import sheet as a new screen. A file from outside the library says so. A name that is taken is
    offered with a number."""
    def shot(name):
        return cells(os.path.join(work, f'lost-{name}.cells'))

    def bottom(name):
        h = size(shot(name))[1]
        return ' '.join(' '.join(''.join(' ' if c == '·' or speck(c) else c for c in text(shot(name), y)).split()) for y in range(h - 3, h))

    def session(name, lines, args=(), shelf='data', screen_size='120x36'):
        script = os.path.join(work, name + '.script')
        with open(script, 'w') as f:
            f.write('\n'.join(['wait 300'] + lines) + '\n')
        run = subprocess.run([STUDIO, '--size', screen_size, '--script', script] + list(args), cwd=work, env=dict(ENV, XDG_DATA_HOME=os.path.join(work, shelf)),
                             capture_output=True, text=True, timeout=patient(600))
        expect(run.returncode == 0, f'{name}: Argand Stage exited with {run.returncode}:\n{run.stdout}{run.stderr}')
        return run

    def folder(shelf):
        return os.path.join(work, shelf, 'argand', 'studio', 'screens')

    def listed(name):
        """The names in the library's list, as they are drawn."""
        grid = shot(name)
        return [line[:24].strip() for line in (text(grid, y, 6, 60) for y in range(8, size(grid)[1] - 6)) if re.search(r'\d{4}-\d\d-\d\d \d\d:\d\d', line)]

    # Exports.
    expect(os.path.join(work, 'untitled-export').replace(' ', '') in bottom('first').replace(' ', ''), f'the export does not say where it is: {bottom("first")}')
    asked = screen(shot('asked'))
    for words in ('untitled-export is already there.', 'export beside it', 'untitled-export-2', 'write over it', 'do not export'):
        expect(words in asked, f'the second export does not ask "{words}":\n{asked}')
    expect('is already there' not in screen(shot('stayed')) and 'Nothing was exported.' in bottom('stayed'), f'Escape did not leave the question: {bottom("stayed")}')
    expect(os.path.exists(os.path.join(work, 'untitled-export-2', 'project.json')), 'an export beside the first was not written')
    changed = os.path.join(work, 'untitled-export', 'README.md')
    with open(changed, 'w') as f:
        f.write('mine')
    session('export-again', ['key e ctrl', 'wait 200', 'key escape', 'wait 200', 'key e ctrl', 'wait 200', 'key enter', 'wait 300'])
    with open(changed) as f:
        expect(f.read() == 'mine', 'an export wrote over a changed file without being told to')
    expect(os.path.exists(os.path.join(work, 'untitled-export-3', 'project.json')), 'the third export is not in a folder of its own')
    session('export-over', ['key e ctrl', 'wait 200', 'key w', 'wait 300', 'dump lost-over.cells'])
    with open(changed) as f:
        expect(f.read() != 'mine' and 'Exported to ' in bottom('over'), 'the answer "write over it" did not write')
    expect(not os.path.exists(os.path.join(work, 'untitled-export-4')), 'writing over an export made another folder too')

    # A design file, opened from the import sheet, is a new screen with no file; the file stays.
    design = os.path.join(work, 'untitled-export', 'project.json')
    with open(design) as f:
        held = json.load(f)
    held['name'] = 'From a file'
    with open(os.path.join(work, 'outside.json'), 'w') as f:
        json.dump(held, f)
    with open(os.path.join(work, 'broken.json'), 'w') as f:
        f.write('{"name": ')
    session('design', ['key i', 'wait 200', 'text broken.json', 'key enter', 'wait 200', 'dump lost-broken.cells'] + ['key backspace'] * 11 +
            ['text outside.json', 'key enter', 'wait 400', 'dump lost-design.cells'])
    expect('broken.json: not valid JSON' in screen(shot('broken')), 'a damaged design file does not say what is wrong')
    expect(' From a file ' in text(shot('design'), 1) and 'not saved yet' in text(shot('design'), 2), f'the design file did not open as a new screen: {text(shot("design"), 1)}')
    expect('outside.json opened as a new screen' in bottom('design') and 'I M P O R T' not in screen(shot('design')), f'nothing says what opened: {bottom("design")}')
    session('outside', ['dump lost-outside.cells', 'key l ctrl', 'wait 300', 'dump lost-outside-library.cells', 'key escape', 'wait 200', 'key e ctrl', 'wait 300'], ['outside.json'])
    expect('outside.json is outside your library' in bottom('outside'), f'a file from the command line does not say that it is outside the library: {bottom("outside")}')
    expect('outside.json is open, a file outside this library' in screen(shot('outside-library')), 'the library does not say that the open file is not in it')
    expect(os.path.isdir(os.path.join(work, 'outside-export')) and not os.path.exists(os.path.join(work, 'outside.json-export')), 'outside.json did not export to outside-export')

    # Many screens: the list reaches the last one, by keys and by the wheel, and says how many there are.
    many = folder('many')
    os.makedirs(many)
    for i in range(200):
        with open(os.path.join(many, f'design-{i:03}.argand.json'), 'w') as f:
            json.dump(dict(held, name=f'Design {i:03}'), f)
    with open(os.path.join(many, 'index.json'), 'w') as f:
        json.dump([{'file': f'design-{i:03}.argand.json', 'name': f'Design {i:03}', 'saved': '2026-01-01 10:00'} for i in range(200)], f)
    session('many', ['key l ctrl', 'wait 500', 'dump lost-many.cells', 'wheel 20 12 12', 'wait 300', 'dump lost-wheeled.cells', 'key end', 'wait 300', 'dump lost-end.cells', 'key enter', 'wait 300', 'dump lost-last.cells'], shelf='many')
    expect(listed('many')[0] == 'Design 000' and re.search(r'1-\d+ of 200', screen(shot('many'))), f'the list of 200 screens does not say how many there are: {listed("many")}')
    expect('Design 012' in listed('wheeled'), f'the wheel did not move the list: {listed("wheeled")}')
    expect(listed('end')[-1] == 'Design 199' and '-200 of 200' in screen(shot('end')), f'End did not go to the last screen: {listed("end")}')
    expect(' Design 199 ' in text(shot('last'), 1), f'the last screen of the list did not open: {text(shot("last"), 1)}')
    session('few-rows', ['key l ctrl', 'wait 500', 'key down', 'key down', 'key down', 'key down', 'key down', 'key down', 'key down', 'wait 200', 'dump lost-small.cells'], shelf='many', screen_size='80x24')
    expect('Design 007' in screen(shot('small')) and 'Design 000' not in screen(shot('small')), 'at 80x24 the row that is chosen is not shown')

    # Two screens of one name are offered two names.
    piece = ['key /', 'text Rule', 'key enter', 'wait 200', 'key escape']
    save = ['key s ctrl', 'wait 300']
    for run in ('one', 'two'):
        session(f'named-{run}', piece + save + [f'dump lost-named-{run}.cells', 'key enter', 'wait 500'], shelf='kept')
    kept = folder('kept')
    with open(os.path.join(kept, 'index.json')) as f:
        expect([e['name'] for e in json.load(f)] == ['Untitled 2', 'Untitled'], 'a second screen with no name of its own was not offered another name')

    # A damaged list, a lost one, and one that names a file that is gone.
    for index, shape in (('damaged', 'this is not json'), ('lost', None), ('gone', '[{"file":"gone.argand.json","name":"Gone","saved":"2026-01-01 10:00"}]')):
        if shape is None:
            os.remove(os.path.join(kept, 'index.json'))
        else:
            with open(os.path.join(kept, 'index.json'), 'w') as f:
                f.write(shape)
        session(index, ['key l ctrl', 'wait 400', f'dump lost-{index}.cells', 'key home', 'key enter', 'wait 300', f'dump lost-{index}-opened.cells'], shelf='kept')
        expect(sorted(listed(index)) == sorted(['Untitled', 'Untitled 2'] + (['Gone'] if index == 'gone' else [])), f'a {index} list hides screens: {listed(index)}')
    expect('L I B R A R Y' in screen(shot('gone-opened')) and 'gone.argand.json is not there any more' in bottom('gone-opened'), f'opening a file that is gone says nothing: {bottom("gone-opened")}')
    expect('gone.argand.json is not in the' in screen(shot('gone')), 'the list does not say that a file is gone')
    with open(os.path.join(kept, 'index.json'), 'w') as f:
        f.write('this is not json')
    session('saved-after', piece + save + ['key enter', 'wait 500'], shelf='kept')
    with open(os.path.join(kept, 'index.json')) as f:
        expect(sorted(e['name'] for e in json.load(f)) == ['Untitled', 'Untitled 2', 'Untitled 3'], 'a save after the list was damaged lost the others')

    # Deleting asks; Escape and the first answer keep it. The screen that is open stays open, with no file.
    session('delete', ['key l ctrl', 'wait 400', 'key home', 'key delete', 'wait 200', 'dump lost-delete.cells', 'key escape', 'wait 200', 'dump lost-kept.cells', 'key delete', 'wait 200', 'key enter', 'wait 200', 'dump lost-kept-again.cells',
                       'key enter', 'wait 300', 'key l ctrl', 'wait 400', 'key home', 'key delete', 'wait 200', 'key d', 'wait 400', 'dump lost-deleted.cells', 'key escape', 'wait 200', 'dump lost-open.cells', 'key q ctrl', 'wait 300', 'dump lost-leaving.cells'], shelf='kept')
    asked = screen(shot('delete'))
    for words in ('Delete Untitled 3?', "The library's Git history still has it", 'keep it', 'delete it', 'untitled-3.argand.json'):
        expect(words in asked, f'deleting does not ask "{words}":\n{asked}')
    for name in ('kept', 'kept-again'):
        expect('Untitled 3' in listed(name) and 'L I B R A R Y' in screen(shot(name)), f'the screen went without being told to ({name})')
    expect(sorted(listed('deleted')) == ['Untitled', 'Untitled 2'] and 'Deleted Untitled 3.' in bottom('deleted'), f'the screen was not deleted: {listed("deleted")}, {bottom("deleted")}')
    expect(' Untitled 3 ' in text(shot('open'), 1) and 'not saved yet' in text(shot('open'), 2), 'the open screen went with its file')
    expect('has changes that are not saved' in screen(shot('leaving')), 'leaving Argand Stage with a deleted screen open does not ask')
    expect(not os.path.exists(os.path.join(kept, 'untitled-3.argand.json')), 'the deleted file is still there')
    log = subprocess.run(['git', '-C', kept, 'log', '-1', '--format=%s'], env=ENV, capture_output=True, text=True).stdout.strip()
    was = subprocess.run(['git', '-C', kept, 'show', 'HEAD~1:untitled-3.argand.json'], env=ENV, capture_output=True, text=True).stdout
    clean = subprocess.run(['git', '-C', kept, 'status', '--porcelain'], env=ENV, capture_output=True, text=True).stdout
    expect(log == 'Delete Untitled 3' and '"Untitled 3"' in was and not clean, f'the history does not keep what was deleted: {log!r}, {clean!r}')
    print('  exports ask; 200 screens listed; damaged, lost and wrong lists hide nothing; deleting asks, and the history keeps it')


def check_dropped(work, out):
    """A file goes where it was dropped: a row of the desk that asks for one takes a path that is pasted into it, and a
    resource that still waits for its file does. A file nothing takes is named, with what to do. Pasted text goes into
    the field that is being typed in. Letters are typed as they are, in the import sheet and in the packs' filter."""
    def shot(name):
        return cells(os.path.join(work, f'dropped-{name}.cells'))

    def session(name, lines, screen_size='120x36'):
        script = os.path.join(work, name + '.script')
        with open(script, 'w') as f:
            f.write('\n'.join(['wait 300'] + lines) + '\n')
        studio(work, ['--size', screen_size, '--script', script], name)

    def bottom(name):
        """The message, in as many rows as it has."""
        h = size(shot(name))[1]
        return ' '.join(' '.join(text(shot(name), y).split()) for y in range(h - 3, h))

    expect('/tmp/café' in screen(shot('typed')), 'é typed into the import path is not there')
    expect('/tmp/caf' in screen(shot('back')) and 'café' not in screen(shot('back')), 'Backspace did not take back one letter')
    for name, words in (('keys-import', 'one2c1i'), ('keys-packs', '⌕ c1isky')):
        seen = screen(shot(name))
        expect(words in seen, f'keys pressed one by one are not typed ({name})')
    expect('C O D E' not in screen(shot('after')) and ' VELVET ' not in screen(shot('after')), 'a letter typed in a sheet did something to the desk under it')
    # The stars in the sky move; the words do not.
    desk = [[''.join(c for c in text(shot(name), y, 0, 47) if c == ' ' or c.isalnum()).split() for y in range(1, 33)] for name in ('before', 'after')]
    expect(desk[0] == desk[1], f'letters typed in a sheet changed the desk under it: {[r for r in zip(*desk) if r[0] != r[1]]}')
    packs = screen(shot('packs'))
    expect('⌕ sky' in packs and 'Select a piece to save it' not in packs, 'the packs filter did not take the letter s')

    with open(os.path.join(work, 'banner.ans'), 'w') as f:
        f.write('\x1b[31mHARBOUR\x1b[0m')
    with open(os.path.join(work, 'notes.xyz'), 'w') as f:
        f.write('nothing Argand Stage knows')
    banner, notes = os.path.join(work, 'banner.ans'), os.path.join(work, 'notes.xyz')
    make = ['click-on DETAILS', 'wait 200', 'click-on + new resource', 'wait 300', 'text art', 'key enter', 'wait 300']
    session('dropped-art', make + ['paste ' + banner, 'wait 300', 'dump dropped-art.cells', 'key s ctrl', 'wait 300', 'key enter', 'wait 500'], '170x50')
    commands = project(work)['commands']
    expect(any(c.get('op') == 'art' and base64.b64decode(c.get('ansiBase64', '')) == b'\x1b[31mHARBOUR\x1b[0m' for c in commands),
           f'the file dropped on the art\'s row is not in it: {commands}, {bottom("art")}')
    session('dropped-other', ['paste ' + notes, 'wait 200', 'dump dropped-other.cells', 'key /', 'wait 100', 'paste prompt', 'wait 200', 'dump dropped-filter.cells', 'key escape', 'wait 100',
                              'key /', 'text Label', 'key enter', 'wait 300', 'click-on @to=40 @from=12 A quiet line', 'wait 300', 'key end', 'paste and more', 'wait 100', 'dump dropped-field.cells'])
    expect('notes.xyz was not used.' in bottom('other') and 'choose a row that asks for one first' in bottom('other'), f'a file nothing takes is not named: {bottom("other")}')
    expect('⌕' in screen(shot('filter')) or '/ prompt' in screen(shot('filter')), 'pasted text did not go into the filter')
    expect(re.search(r'A quiet lineand\s+more', no_sky('\n'.join(line[:44] for line in screen(shot('field')).split('\n')))), 'pasted text did not go into the field being typed in')
    print('  a file into the row that asks for it, one nothing takes named, pasted text where it is typed')


def check_code_view(work, out):
    """The code view has the keys while it is open: none changes the screen it covers. It shows long lines whole, and
    stops at its end. A message longer than the window goes on in more rows, a note loses no letters, and a number that
    cannot stay as typed says what it is now."""
    def shot(name):
        return cells(os.path.join(work, f'code-{name}.cells'))

    def sheet(name):
        """The code view's rows as they are read: what is under the glass keeps its letters in the frame, nearly the
        colour of the ground."""
        grid = shot(name)
        return [''.join(chr(grid[(x, y)][0]) if (x, y) in grid and contrast(*grid[(x, y)][1:]) >= 2 else ' ' for x in range(54, 120)) for y in range(36)]

    def code(name):
        """The code as it is shown: each line with its number, its rows put together."""
        rows, found = sheet(name), {}
        at = None
        for y in range(6, 33):
            row = rows[y]
            number = re.match(r'.? *(\d+) ', row[:8])
            at = int(number.group(1)) if number else at
            if at is not None:
                found[at] = found.get(at, '') + row[8:].rstrip(' ┃│')
        return found

    expect('C O D E' in sheet('open')[4] and 'esc closes' in ''.join(sheet('open')), 'the code view does not say how it closes')
    for name in ('keys', 'closed'):
        expect('label1' in text(shot(name), 6, 0, 47), f'a key pressed over the code view deleted the piece behind it ({name})')
    expect('The code view has the keys. Escape closes it.' in screen(shot('keys')), 'a key the code view does not use says nothing')
    expect('label1' not in text(shot('deleted'), 6, 0, 47), 'Delete does not delete when the code view is closed')
    long = ('    {"op": "panel", "id": "__screen", "fill": "#120a13"},', '        "columns": {"min": 96, "max": 96, "bounded": true},')
    expect(all(line in code('json').values() for line in long), f'a long line of the code is cut: {code("json")}')
    expect(code('end') == code('still') and code('end') and max(code('end')) >= max(code('json')), 'the code view goes past its end')
    expect(1 in code('home'), 'Home does not go to the first line')

    def session(name, lines, size='120x36'):
        script = os.path.join(work, name + '.script')
        with open(script, 'w') as f:
            f.write('\n'.join(['wait 300'] + lines) + '\n')
        studio(work, ['--size', size, '--script', script], name)

    note = 'This screen keeps watch over every region and says where to look first when something is wrong'
    session('code-note', ['click-on DETAILS', 'wait 200', 'click-on @to=12 note', 'wait 100', 'key enter', 'text ' + note, 'key enter', 'wait 300', 'dump code-note.cells',
                          'click-on @to=12 columns', 'wait 100', 'key enter'] + ['key backspace'] * 3 + ['text 5000', 'key enter', 'wait 200', 'dump code-columns.cells'])
    rows = [''.join(' ' if speck(c) else c for c in text(shot('note'), y, 2, 45)).strip() for y in range(36)]
    expect(note in re.sub(r'\s+', ' ', ' '.join(rows)), f'the note loses letters: {rows}')
    expect('columns is 4000: that is the most it takes here.' in screen(shot('columns')), f'a number that was changed says nothing: {text(shot("columns"), 35)}')
    # The path a save tells of, whole at 80 columns.
    session('code-saved', ['key s ctrl', 'wait 300', 'key enter', 'wait 400', 'dump code-saved.cells'], '80x24')
    said = ''.join(text(shot('saved'), y)[3:].strip() for y in range(21, 24))
    expect(library(work).replace(' ', '') + ').' in said.replace(' ', ''), f'the message is cut: {said}')
    print('  keys stay in the code view; long lines, a long note and a long message are whole')


def check_command_line(work, out):
    """--help says what there is and starts nothing; an option that is not one, one without its value, a number that is
    none and a file that is not a design are refused, by name. A design that is there and cannot be read is not taken
    for a new one. The import sheet says that what it read is open."""
    def run(*args):
        done = subprocess.run([STUDIO] + list(args), cwd=work, env=ENV, capture_output=True, text=True, timeout=patient(60))
        return done.returncode, done.stdout, done.stderr

    for flag in ('--help', '-h'):
        code, said, _ = run(flag)
        expect(code == 0 and '--import FILE' in said and 'Ctrl+Q' in said, f'{flag}: {code}: {said}')
    expect(max(len(line) for line in run('--help')[1].split('\n')) <= 118, 'the help is wider than 118 columns')
    for args, why in ((['--bogus'], 'there is no option --bogus'), (['--sample'], '--sample needs a value'), (['--scene-seconds', 'abc'], 'abc is not a number'), (['--scene-seconds', '-1'], '-1 is not a number from 0 up'),
                      (['design.txt'], 'design.txt is not a design')):
        code, _, said = run(*args)
        expect(code == 2 and why in said, f'{args}: {code}: {said}')
    # Every option Argand Stage reads is in the help.
    with open(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'main.c')) as f:
        options = set(re.findall(r'argv\[i\], "(--[a-z-]+)"', f.read()))
    missing = sorted(o for o in options if o not in run('--help')[1])
    expect(len(options) > 10 and not missing, f'the help leaves out {missing}')
    hidden = os.path.join(work, 'hidden.json')
    with open(hidden, 'w') as f:
        f.write('{}')
    os.chmod(hidden, 0)
    if not os.access(hidden, os.R_OK):          # root reads every file
        code, _, said = run('--size', '80x24', '--dump', 'hidden.cells', hidden)
        expect(code == 1 and 'cannot be read' in said, f'a design that cannot be read is taken for a new one: {code}: {said}')
    os.chmod(hidden, 0o600)
    with open(os.path.join(work, 'one.c'), 'w') as f:
        f.write('const char *s = "{\\"op\\":\\"label\\",\\"id\\":\\"a\\",\\"text\\":\\"Harbour\\"}";\n')
    script = os.path.join(work, 'sheet.script')
    with open(script, 'w') as f:
        f.write('wait 300\nkey i\nwait 200\ntext one.c\nkey enter\nwait 400\ndump sheet.cells\n')
    studio(work, ['--size', '120x36', '--script', script], 'sheet')
    said = screen(cells(os.path.join(work, 'sheet.cells')))
    expect('one.c is open as a new screen, under this sheet. Escape shows it.' in said, f'the import sheet does not say that the program is open:\n{said}')
    print(f'  {len(options)} options in the help; five command lines refused by name')


def check_one_press(work, out):
    """Moving the pointer over a sample, or over a screen in the library, lights it; one press opens it, and the name at
    the top and the bottom line say what is open now. The second press of a double click does nothing: not on Argand Stage
    under the list, and not on the question about unsaved work, which a press asks first. The history of the screen under
    the pointer shows when the pointer rests, and not while it only crosses the list; an earlier version takes two
    presses."""
    def shot(name):
        return cells(os.path.join(work, f'press-{name}.cells'))

    def bar(name):
        return ''.join(' ' if speck(c) else c for c in text(shot(name), 1))

    def status(name):
        return text(shot(name), 35)

    def lit(name, *rows):
        """Which of these rows is lit: dark letters on the accent."""
        grid = shot(name)
        found = []
        for row in rows:
            for y in range(4, 34):
                if row in text(grid, y, 4, 29):
                    _, ink, ground = grid[(4 + text(grid, y, 4, 29).index(row), y)]
                    found += [row] if ink < ground else []
                    break
        return found

    samples = ('Operations', 'Sign up')
    expect(lit('over-first', *samples) == ['Operations'] and lit('over-second', *samples) == ['Sign up'], f'the sample under the pointer is not the lit one: {lit("over-first", *samples)}, {lit("over-second", *samples)}')
    expect('S A M P L E S' in screen(shot('over-second')), 'moving the pointer opened a sample')
    opened = screen(shot('opened'))
    expect('S A M P L E S' not in opened and ' Sign up ' in bar('opened'), f'one press did not open the sample: {bar("opened").strip()}')
    expect('Sign up is open as a new screen' in status('opened'), f'nothing says what is open now: {status("opened").strip()}')
    expect('not saved yet' in text(shot('opened'), 1) + text(shot('opened'), 2), 'a sample just opened does not say that it is not saved')
    # The name is lit while it is news, and then it is not.
    x = text(shot('opened'), 1).index('Sign up')
    expect(contrast(*shot('opened')[(x, 1)][1:]) >= 4.5 and shot('opened')[(x, 1)][2] != shot('later')[(x, 1)][2], 'the name of what was opened is not lit')
    expect(shot('later')[(x, 1)][1] > shot('later')[(x, 1)][2], 'the name stays lit')
    # A double click opened one sample and touched nothing else: no piece is selected, nothing moved, nothing is changed.
    expect(' FASHIONABLY LATE ' in bar('double') and '●' not in bar('double'), f'the second press of a double click did something: {bar("double").strip()}')
    # On unsaved work the same double click asks, and answers nothing.
    asked = screen(shot('asked'))
    expect('U N S A V E D   C H A N G E S' in asked and 'S A M P L E S' in asked, 'a double click on a sample answered the question about unsaved work')
    grid = shot('asked')
    answers = {name: next((grid[(x, y)][1:] for y in range(36) for x in [text(grid, y).find(name)] if x >= 0), None) for name in ('save, then go on', 'go on without saving')}
    expect(answers['save, then go on'][0] < answers['save, then go on'][1] and answers['go on without saving'][0] > answers['go on without saving'][1],
           'the resting pointer chose the answer that loses the changes')
    pressed = 'Operations'
    expect('U N S A V E D' not in screen(shot('answered')) and f' {pressed}' in bar('answered'),
           f'an answer to the question after a double click was not taken: {pressed} was pressed, and the bar says {bar("answered").strip()}')
    # The library: the history follows the pointer when it rests on a screen, and stays when it crosses one.
    def history(name):
        return [' '.join(line.split()[3:]) for line in (text(shot(name), y, 50, 116) for y in range(7, 33)) if re.match(r' *[0-9a-f]{7} ', line)]

    first, second = 'Save Operations', 'Save Sign up'
    expect(history('crossed') == [first] and lit('crossed', *samples) == ['Sign up'], f'crossing the list changed the history: {history("crossed")}, lit {lit("crossed", *samples)}')
    expect(history('rested') == [second], f'the history is not that of the screen the pointer rests on: {history("rested")}')
    expect(history('reached') == [second], f'on the way to the history it changed: {history("reached")}')
    expect('L I B R A R Y' in screen(shot('version')) and 'restore this version' in screen(shot('version')), 'the first press on an earlier version did more than choose it')
    expect('is back as it was at' in status('restored'), f'the second press did not restore the version: {status("restored").strip()}')
    expect('L I B R A R Y' not in screen(shot('library')) and ' Operations ' in bar('library') and 'Opened Operations from the library.' in status('library'),
           f'one press did not open the library screen: {bar("library").strip()} / {status("library").strip()}')
    print('  one press opened a sample and a library screen; the second press of a double click did nothing, over Argand Stage and over the question')


# Every state of the list in escape.c, and how a person gets into it. Each line is a tower: what is under it first, then
# state after state on top of it, in a window of 120 by 36 on the screen of states.json. An entry is the name the trace
# gives the new state, or the names of two entered at once, innermost first, and the steps that enter it. A state added to the list is added here too: the
# check fails for one that is never entered.
PLAIN, SLIDING, CARD = 'click-on @from=50 A plain', 'click-on @from=50 A sliding', 'click 90 15'
ROW = ('a row of the desk', ['click-on @to=14 width', 'wait 600'])
TYPED = ('a value typed on the desk', ['key 3', 'text 3'])
ESCAPES = [
    [('a piece', [PLAIN]), ROW, TYPED],
    [('a piece', [CARD]), ('a part', ['click-on @to=30 card-paint']), ('a row of the desk', ['key down', 'key down']), ('the menu', ['key m'])],
    [('a piece', [CARD]), ROW, ('the code view', ['key c']), ('the help', ['key ?'])],
    [('a piece', [CARD]), ('all options', ['key o']), ('a value typed in all options', ['click-on @to=18 ambiguous', 'wait 600', 'key 2', 'text 2'])],
    [('a piece', [CARD]), ROW, ('all options', ['key o']), ('a picker', ['click-on @to=20 wrap', 'wait 300', 'text wo'])],
    [('a piece', [PLAIN, 'wait 300', 'wheel 10 14 9']), (('a picker', 'a row of the desk'), ['click-on @to=14 material'])],
    # A row that is cut off at the lower edge of the desk: the desk scrolls to show it whole, and back.
    [('a piece', [PLAIN, 'wait 300', 'wheel 10 14 8']), (('a picker', 'a row of the desk'), ['click-on @to=14 material'])],
    [('a piece', [PLAIN]), ('using the screen', ['key f2']), ('the code view', ['click-on @top=1 code']), ('the name', ['click-on @top=1 States', 'text Other'])],
    [('a piece', [PLAIN]), ('using the screen', ['key f2']), ('the help', ['click-on @top=1 ?'])],
    [('a piece', [SLIDING]), ('a key on the timeline', ['click 66 32']), ('the length', ['click-on 10 s']), ('the length typed', ['key 7'])],
    [('a resource', ['click-on @to=14 tint']), ('a row of the desk', ['key down', 'key down'])],
    [(('a value typed on the desk', 'a file asked for', 'a row of the desk'), ['click-on + new resource', 'wait 300', 'text outline-font', 'key enter'])],
    [('the filter of the shelf', ['key /', 'text la'])],
    [('a piece', [PLAIN]), ('the filter of the shelf', ['key /', 'text la'])],
    [('the filter of the shelf', ['key /', 'text la']), ('the examples of a component', ['key down', 'wait 300'])],
    [('a piece', [PLAIN]), ROW, ('the packs', ['key p', 'wait 300', 'text glass'])],
    [('a piece', [PLAIN]), ROW, ('the import sheet', ['key i', 'wait 300', 'text nothing.c'])],
    [('a piece', [PLAIN]), ("a piece's name", ['key r', 'key backspace', 'text other'])],
    [('a piece', [PLAIN]), ('the list of pieces', ['key l']), ("a piece's name", ['key r', 'text -two'])],
    [('a piece', [PLAIN]), ('the list of pieces', ['key l']), ('a question', ['key q ctrl'])],
]
# And over a screen that was never saved, with one label on it.
LABEL = 'click-on @from=50 A quiet line'
ESCAPES_UNSAVED = [
    [('a piece', [LABEL]), ROW, ('the library', ['key l ctrl']), ('the save sheet', ['key s ctrl', 'wait 300', 'text Other'])],
    [('a piece', [LABEL]), ROW, ('the samples', ['key o ctrl', 'wait 300', 'key down']), ('a question', ['key enter']),
     ('the save sheet', ['key enter', 'wait 300', 'text Other'])],
    [('a piece', [LABEL]), ('all options', ['key o']), ('a question', ['key q ctrl']), ('the save sheet', ['key enter'])],
    [('a piece', [LABEL]), ('the code view', ['key c']), ('the help', ['key ?']), ('the save sheet', ['key s ctrl'])],
]

# And in a project of several screens (DESK), whose tab of the bar is open: the map lies over all of it.
MAP, MOVE = ('the map of the moves', ['key s']), ('a move', ['key enter'])
DATA = ('the data of the project', ['key d', 'wait 400'])
ESCAPES_SCREENS = [
    [MAP, MOVE, ('the look of a move', ['click-on Both, again and again'])],
    [MAP, MOVE, ('a control of the screens', ['click-on 0.42 s', 'key 2', 'text 2'])],
    [MAP, MOVE, ('a control of the screens', ['click-on circular-iris', 'wait 300', 'text wipe'])],
    [MAP, ('the help', ['key ?'])],
    # A control in the bar has the keys, and what is typed into it lies over that.
    [(('a control of the screens', 'a line of the screens'), ['click-on @n=3 @to=40 Overview', 'text Other'])],
    [DATA, ('a control of the screens', ['click-on @dx=17 Highest', 'text 7'])],
    [DATA, ('the cases side by side', ['click-on All cases side by side', 'wait 600'])],
    [DATA, ('the help', ['key ?'])],
]


# What can be dragged: what is chosen first, where the button goes down and where the pointer is when Escape is pressed.
DRAGS = [
    ('a piece', [PLAIN], '60 8', '72 13'),
    ('a piece that moves with time', [SLIDING], '60 11', '72 15'),
    ('the corner of a piece', [PLAIN], '78 9', '90 13'),
    ('a number of the desk', [PLAIN] + ROW[1], '22 16', '32 16'),
    ('the time', [PLAIN], '100 31', '110 31'),
    ('a key on the timeline', [SLIDING], '96 32', '110 32'),
    ('a number in all options', [CARD, 'key o'], '37 15', '47 15'),
]


def check_escape(work, out):
    """One press of Escape leaves the innermost thing a person is in, and only that, whatever it is: what was under it is
    drawn as it was before, with its scroll, its focus and its selection. Every state of the list in escape.c is entered
    here, over as much as it can lie over, and left again; every window over every state of the desk too; and a press
    with nothing open does nothing, and does not leave Argand Stage. A drag is put back where it began."""
    # The blocks of the small pictures, which go on moving, and the dots of the sky.
    skipped = set(range(0x2580, 0x25a0)) | set(range(0x1cd00, 0x1ceb0)) | set(range(0x1fb00, 0x1fbf0)) | set(range(0x2800, 0x2900)) | set(map(ord, '·∙⋆✦✧.+*'))

    def drawn(name):
        """The frame but for its bottom line and the stars of the sky."""
        grid = cells(os.path.join(work, f'{name}.cells'))
        w, h = size(grid)
        return [''.join(' ' if grid.get((x, y), (32,))[0] in skipped or faint(grid.get((x, y), (32, 0, 0))) else chr(grid.get((x, y), (32,))[0]) for x in range(w)).rstrip() for y in range(h - 1)]

    def traced(what, args, lines):
        script = os.path.join(work, what + '.script')
        with open(script, 'w') as f:
            f.write('\n'.join(lines) + '\n')
        run = subprocess.run([STUDIO, '--size', '120x36'] + args + ['--script', script], cwd=work, env=dict(ENV, ARGAND_KIT_SCRIPT_TRACE='1'),
                             capture_output=True, text=True, timeout=patient(600))
        expect(run.returncode == 0, f'{what}: Argand Stage exited with {run.returncode}:\n{run.stderr[-3000:]}')
        return [line for line in run.stderr.split('\n') if line.startswith(('states: ', 'in:', 'escape: '))]

    def states(line):
        return [s.strip() for s in line[3:].split('|') if s.strip()]

    def one_at_a_time(what, trace):
        """Each press left the innermost state of those a person was in, and no other. The states left, in order."""
        before, left = [], []
        for i, line in enumerate(trace):
            if line.startswith('in:'):
                before = states(line)
            elif line.startswith('escape: ') and line != 'escape: nothing is open':
                name = line[8:]
                after = states(trace[i + 1]) if i + 1 < len(trace) and trace[i + 1].startswith('in:') else None
                # The desk goes back to the row it was on: a part, a resource and a file asked for lay over that row and hid it.
                hid = ['a row of the desk'] if name in ('a part', 'a resource', 'a file asked for') else []
                expect(before and before[0] == name and after in (before[1:], hid + before[1:]), f'{what}: Escape left "{name}" of {before}, and then there was {after}')
                left.append(name)
        return left

    def climb(what, towers, args, start):
        """Enters the states of each tower one over the other and leaves them one press at a time."""
        def names(entry):
            return [entry[0]] if isinstance(entry[0], str) else list(entry[0])

        lines, shots, wanted = list(start), [], []
        for t, tower in enumerate(towers):
            lines += ['move 60 28', 'wait 100', f'dump {what}-{t}-0-up.cells']       # the pointer where nothing lights up under it
            for k, (_, steps) in enumerate(tower):
                lines += steps + ['move 60 28', 'wait 900', f'dump {what}-{t}-{k + 1}-up.cells']
            for k in range(len(tower), 0, -1):
                for name in names(tower[k - 1]):
                    lines += ['key escape', 'wait 900']
                    wanted.append((t, name))
                lines += [f'dump {what}-{t}-{k - 1}-down.cells']
                shots.append((t, k))
            lines += ['key escape', 'wait 100']
        trace = traced(what, args, lines + [f'dump {what}-end.cells'])
        left = one_at_a_time(what, trace)
        for (t, name), got in zip(wanted, left):
            expect(name == got, f'{what}, tower {t}: Escape left "{got}", not "{name}"')
        expect(len(left) == len(wanted), f'{what}: {len(left)} of {len(wanted)} presses left something')
        expect(trace.count('escape: nothing is open') == len(towers), f'{what}: a press with nothing open left something')
        for t, k in shots:
            name, was, now = names(towers[t][k - 1])[0], drawn(f'{what}-{t}-{k - 1}-up'), drawn(f'{what}-{t}-{k - 1}-down')
            # A row or a key that is chosen is told from the others by its colour alone.
            expect(name in ('a row of the desk', 'a key on the timeline') or drawn(f'{what}-{t}-{k}-up') != was, f'{what}, tower {t}: "{name}" is not to be seen')
            rows = [(y, a, b) for y, (a, b) in enumerate(zip(was, now)) if a != b]
            expect(not rows, f'{what}, tower {t}: leaving "{name}" did not bring back what was under it: ' +
                   ''.join(f'\n  row {y}\n    was {a}\n    is  {b}' for y, a, b in rows[:4]))
        return [s.strip() for s in trace[0][8:].split('|')], left

    still = ['wait 300', 'key space', 'key home', 'wait 300']
    # The screen's own rows are scrolled to its resources, which the list of pieces leaves no room for, and stay so.
    # Changed before the first tower: a press on a key of the timeline changes its easing, and the top bar is to say the same before and after.
    known, left = climb('towers', ESCAPES, [os.path.join(HERE, 'states.json')], still + [PLAIN, 'key right', 'key left', 'click 112 24', 'wait 300', 'wheel 10 14 8', 'wait 300'])
    left += climb('unsaved', ESCAPES_UNSAVED, [], ['wait 300', 'key /', 'text Label', 'key enter', 'wait 300', 'click 60 8'] + still)[1]
    # What is said of a file outside the library goes by itself after some seconds: the towers begin when it is gone.
    left += climb('screens', ESCAPES_SCREENS, [desk_made(work)], ['wait 9000', 'click-on SCREENS'] + still)[1]

    # Drags: what was dragged goes back, at once, and the button coming up afterwards does nothing.
    def drags(what, dragged, args, start):
        lines = list(start)
        for i, (_, chosen, down, to) in enumerate(dragged):
            lines += chosen + ['move 60 28', 'wait 900', f'dump {what}-{i}-before.cells', f'down {down}', 'wait 100', f'move {to.split(" ", 2)[0]} {to.split()[1]}', 'wait 300',
                      f'dump {what}-{i}-dragged.cells', 'key escape', 'wait 400', f'up {to}', 'move 60 28', 'wait 900', f'dump {what}-{i}-after.cells'] + ['key escape'] * 4
        trace = traced(what, args, lines + ['wait 300', 'key z ctrl', 'wait 100', f'dump {what}-end.cells'])
        left = one_at_a_time(what, trace)
        expect(left.count('a drag') == len(dragged), f'{what}: {left.count("a drag")} of {len(dragged)} drags were left by Escape')
        for i, (name, *_) in enumerate(dragged):
            before, after = drawn(f'{what}-{i}-before'), drawn(f'{what}-{i}-after')
            expect(drawn(f'{what}-{i}-dragged') != before, f'{name}: nothing was dragged')
            rows = [(a, b) for a, b in zip(before, after) if a != b]
            expect(not rows, f'{name}: Escape did not put it back:' + ''.join(f'\n    was {a}\n    is  {b}' for a, b in rows[:4]))
        end = cells(os.path.join(work, f'{what}-end.cells'))
        return left, text(end, 35), text(end, 1)

    still = ['wait 300', 'key space', 'key home', 'wait 300']
    dragged, said, bar = drags('drags', DRAGS, [os.path.join(HERE, 'states.json')], still)
    expect('Nothing to undo' in said and '●' not in bar, f'a drag taken back left a change: {said.strip()} / {bar.strip()}')
    dragged += drags('pan', [('the view of the canvas', [], '90 15 ctrl', '80 10')], [], still)[0]
    left += dragged
    unmet = [name for name in known if name not in left]
    expect(not unmet, f'no test enters: {", ".join(unmet)}')
    # A key held down is one press (the script of this test): the sheet closed, and the piece under it is still chosen.
    held = screen(cells(os.path.join(work, 'escape-held.cells')))
    expect('A L L   O P T I O N S' not in held and ' label1 ' in held, 'Escape held down left more than one thing')
    print(f'  {len(left)} presses in {len(ESCAPES) + len(ESCAPES_UNSAVED)} towers and {len(DRAGS) + 1} drags, each left one thing')


def check_keyboard(work, out):
    """Tab and its mark are set on the command line, and in the menu while Argand Stage runs: each choice is what the menu
    then says, what the screen then shows, and what is kept in the person's own folder. The last ones are kept."""
    def told(name):
        with open(os.path.join(work, name + '.stop')) as f:
            return [line.split() for line in f if line.startswith('stop ')]

    def row(name, label):
        grid = cells(os.path.join(work, f'menu-{name}.cells'))
        lines = [text(grid, y) for y in range(3, size(grid)[1])]
        found = [line for line in lines if label in line]
        expect(len(found) == 1, f'{name}: {len(found)} rows say "{label}"')
        return found[0]

    def gold(name):
        """How many cells of what Tab is on have the mark's colour behind them, and how many there are."""
        (stop,) = told(name)
        x, y, w, h = map(int, stop[4:8])
        grid = cells(os.path.join(work, name + '.cells'))
        return [grid[at, line][2] for line in range(y, y + h) for at in range(x, x + w)]

    expect(not told('off'), 'tab is off, and Tab came to something')
    expect('it does what it did in each place before' in row('off', 'tab key'), row('off', 'tab key'))
    expect('goes to everything that can be clicked' in row('on', 'tab key'), row('on', 'tab key'))
    for name, says in (('off', 'has a thick frame'), ('fill', 'is filled'), ('none', 'is not shown'), ('calm', 'has a thin frame'), ('strong', 'has a thick frame')):
        expect(says in row(name, 'tab mark'), f'{name}: ' + row(name, 'tab mark'))
    for name in ('on', 'fill', 'none', 'calm'):
        expect(len(told(name)) == 1, f'{name}: Tab came to nothing')
    for name, says, value in (('off', 'how large a named key is for a finger', '44'), ('finger-64', 'for a finger', '64'),
                              ('finger-88', 'for a finger', '88'), ('finger-1', 'is as large as it is drawn', 'as drawn'),
                              ('finger-44', 'for a finger', '44')):
        found = row(name, 'finger ')
        expect(says in found and value in found, f'{name}: {found}')
    expect(len(set(gold('fill'))) == 1 and gold('fill')[0] not in gold('none'), 'the filled mark is not the one colour all over')
    # What Tab comes to first is one row: filled in every way, and the calm one in the palette's colour, not in the amber.
    expect(len(set(gold('calm'))) == 1 and gold('calm')[0] not in gold('none') + gold('fill'), 'the calm mark is not in the colour of the palette')
    kept = [os.path.join(folder, 'keyboard') for folder, _, files in os.walk(work) if 'keyboard' in files]
    expect(len(kept) == 1, f'the settings are kept in {kept}')
    with open(kept[0]) as f:
        lines = f.read().splitlines()
    expect('tab = on' in lines and 'focus-mark = strong' in lines and 'finger = 64' in lines, f'kept: {lines}')
    return 'tab off and on, the mark strong, filled, none and calm, and a finger of 44, 64, 88 and as drawn'


def check_tab_lists(work, out):
    """The packs, the samples and the library show something of the chosen row beside their list. Tab goes over the rows
    and leaves the chosen one chosen, and Right or Up goes on from the row Tab is on."""
    def shot(name):
        return cells(os.path.join(work, name + '.cells'))

    def on(name):
        with open(os.path.join(work, name + '.stop')) as f:
            (stop,) = [line.split() for line in f if line.startswith('stop ')]
        x, y, w = int(stop[4]), int(stop[5]), int(stop[6])
        expect(int(stop[1]) == 301 and int(stop[2]) in (0, 1), f'{name}: Tab is not on a row above the chosen one: {stop}')
        return ''.join(chr(shot(name)[at, y][0]) for at in range(x, x + w)).strip(), int(stop[2])

    def told(name, what):
        found = re.findall(what, screen(shot(name)))
        expect(len(found) == 1, f'{name}: {found}')
        return found[0]

    facts = r'(\S+ / \S+) \u00b7 \d+\u00d7\d+ cells'
    before, tab, right = (told('packs-' + name, facts) for name in ('before', 'tab', 'right'))
    row, _ = on('packs-tab')
    expect(tab == before, f'Tab chose another pack: {before}, then {tab}')
    expect(right != before, f'Right with Tab on {row} left {before} chosen')
    titled = [line for line in screen(shot('packs-right')).splitlines() if row in line[44:]]      # beside the list
    expect(titled, f'Right with Tab on {row} shows {right}')

    slug = r'--sample (\S+)'
    before, tab, up = (told('samples-' + name, slug) for name in ('before', 'tab', 'up'))
    row, data = on('samples-tab')
    expect(tab == before, f'Tab chose another sample: {before}, then {tab}')
    with open(os.path.join(work, 'samples-tab.stop')) as f:
        at = [int(line.split()[5]) for line in f if line.startswith('stop ')][0]
    step = 2 if not ''.join(chr(shot('samples-tab')[x, at + 1][0]) for x in range(5, 26)).strip() else 1
    above = ''.join(chr(shot('samples-tab')[x, at - step * min(data, 1)][0]) for x in range(5, 26)).strip()
    letters = lambda s: ''.join(c for c in s.lower() if c.isalnum())
    expect(letters(up)[:4] == letters(above)[:4], f'Up with Tab on {row} chose {up}, not {above}')

    rows = [sum('delete' in text(shot('library-' + name), y)[:80] for y in range(5, 45)) for name in ('before', 'tab')]
    expect(rows == [1, 2], f'rows of the library that say delete, before Tab and with it: {rows}')
    return f'Tab leaves the choice, the next key takes its row: {row}, then {above}'


def check_menu(work, out):
    """A window too narrow for a button each has a menu button on the top bar, and the menu reaches every function:
    import and packs at 120 columns, library and samples at 90, help at 80. A click outside and Escape close it
    and do nothing else, a letter typed into the shelf's filter does not open it, and at 140 columns the bar has
    every button and no menu button while m still opens the menu."""
    def shot(name):
        return cells(os.path.join(work, name + '.cells'))

    def bar(name):
        # The sky's stars share the row: read the words alone.
        return ''.join(' ' if (speck(c) or c in '\u00b7.+*\u22c6\u2726\u2727') else c for c in text(shot(name), 1)) + ' '

    rows = (('import', "open a program's source as a screen", 'i'), ('packs', 'ready components to preview and place', 'p'),
            ('library', 'your saved screens and their history', 'ctrl+l'), ('samples', 'complete screens to open and take apart', 'ctrl+o'),
            ('save', 'keep this screen in the library', 'ctrl+s'), ('export', 'write this screen as a program in five languages', 'ctrl+e'),
            ('code', 'the program this screen is, as you change it', 'c'), ('help', 'every key and what it does', '?'))
    for columns, hidden, shown in ((120, ('import',), ('packs', 'library', 'samples')), (90, ('import', 'packs', 'library', 'samples'), ()),
                                   (80, ('import', 'packs', 'library', 'samples'), ())):
        line = bar(f'menu-bar-{columns}')
        expect(' menu ' in line, f'no menu button on the bar at {columns} columns: {line!r}')
        for word in hidden:
            expect(f' {word} ' not in line, f'{word} has a button at {columns} columns, and the bar was to give it to the menu: {line!r}')
        for word in shown + ('save', 'export', 'code', 'design', 'Untitled', '?'):
            expect(f' {word} ' in line, f'{word} is not on the bar at {columns} columns: {line!r}')
        expect('ARGAND' in unspaced(line), f'the bar lost its name at {columns} columns: {line!r}')
    wide = bar('menu-bar-140')
    expect(' menu ' not in wide, f'a menu button at 140 columns, where every function has its own: {wide!r}')
    for word in ('import', 'packs', 'library', 'samples', 'save', 'export', 'code', '?'):
        expect(f' {word} ' in wide, f'{word} has no button at 140 columns: {wide!r}')
    for columns in (120, 90, 140, 80):
        opened = screen(shot(f'menu-open-{columns}'))
        expect('MENU' in unspaced(opened) and 'everything on the top bar' in opened, f'the menu did not open at {columns} columns')
        for name, does, key in rows:
            expect(re.search(rf'\u2502\s+{name}\s+{re.escape(does)}\s+{re.escape(key)}\s+\u2502', opened),
                   f'the menu at {columns} columns has no row saying what {name} does and its key, {key}')
        expect('escape closes' in opened, f'the menu at {columns} columns does not say how to leave it')
    imported = screen(shot('menu-import'))
    expect('IMPORT' in unspaced(imported) and 'a program in C, Rust, Go, Python or TypeScript' in imported, 'the menu did not open the import sheet at 120 columns')
    expect('everything on the top bar' not in imported, 'the menu stayed open over the import sheet')
    packs = screen(shot('menu-packs'))
    expect('PACKS' in unspaced(packs) and 'everything on the top bar' not in packs, 'arrows and Enter in the menu did not open the packs sheet')
    shelf = screen(shot('menu-library'))
    expect('LIBRARY' in unspaced(shelf) and 'everything on the top bar' not in shelf, 'the menu did not open the library at 90 columns')
    samples = screen(shot('menu-samples'))
    expect('Operations' in samples and 'Sign up' in samples and 'everything on the top bar' not in samples, 'the menu did not open the samples at 90 columns')
    expect('everything on the top bar' in screen(shot('menu-again')), 'the menu did not open a third time')
    desk = screen(shot('menu-bar-90'))
    for name, how in (('menu-outside', 'a click outside it'), ('menu-escaped', 'Escape')):
        after = screen(shot(name))
        expect('everything on the top bar' not in after, f'{how} did not close the menu')
        expect('BUILD' in unspaced(after) and 'S C R E E N' in after, f'Argand Stage is not back at its desk after {how}')
        for word in ('IMPORT', 'PACKS', 'LIBRARY', 'SAMPLES'):
            expect((word in unspaced(after)) == (word in unspaced(desk)), f'{how} did more than close the menu: {word.lower()} is on the screen')
    typed = screen(shot('menu-filter'))
    expect('everything on the top bar' not in typed, 'a letter typed into the shelf filter opened the menu')
    expect('mm' in typed, 'the letters typed into the shelf filter are not in it')
    helped = screen(shot('menu-help'))
    expect('everything on the top bar' not in helped and 'every key and what it does' not in helped, 'the menu stayed open after its last row was chosen')
    expect('place it at the centre of the stage' in helped, 'the last row of the menu (reached with Up from the first) did not open help')


def gallery_values(work, name, documents):
    """A catalogue of the Gallery's shape in the work directory (name/gallery/catalogue.json, its documents beside the
    gallery folder, as the repository's are), one entry a document; its path."""
    folder = os.path.join(work, name)
    os.makedirs(os.path.join(folder, 'gallery'), exist_ok=True)
    entries = []
    for entry_id, steps in documents:
        with open(os.path.join(folder, entry_id + '.json'), 'w') as f:
            json.dump({'size': [40, 8], 'timeUs': 0, 'steps': steps}, f)
        entries.append({'id': entry_id, 'title': entry_id, 'description': 'a value', 'document': entry_id + '.json'})
    path = os.path.join(folder, 'gallery', 'catalogue.json')
    with open(path, 'w') as f:
        json.dump({'entries': entries}, f)
    return path


def screen_of(fill):
    return [{'op': 'panel', 'id': 'screen', 'fill': fill}]


def check_gallery_values(work, out):
    """A Gallery document's values open in Argand Stage as the screen's own: its define commands are held, a set of one
    is what it starts as, and the project reads back the same. A value under /studio/ (the Stage's own, for a piece's
    rules) and a set of a value the document does not define are refused, each by name."""
    expect(re.search(r'^ok +values-open +0 parts, +320 cells drawn', out, re.M), out[-3000:])
    expect('1 catalogue entries opened as screens, 0 failed' in out, out[-3000:])
    refusals = gallery_values(work, 'refused', [
        ('values-studio', [{'op': 'define', 'path': '/studio/rule/1', 'value': 0}] + screen_of('#11171e')),
        ('values-unset', screen_of('#11171e') + [{'op': 'set', 'path': '/fill', 'value': '#263837'}])])
    run = subprocess.run([STUDIO, '--check-gallery', refusals], cwd=work, capture_output=True, text=True, env=ENV)
    said = run.stdout + run.stderr
    expect(run.returncode == 1 and '2 catalogue entries opened as screens, 2 failed' in said, said[-3000:])
    expect(re.search(r'^FAILED +values-studio .*defines a value under /studio/', said, re.M), said[-3000:])
    expect(re.search(r'^FAILED +values-unset .*sets a value it does not define', said, re.M), said[-3000:])
    # A project file holding a value of its own among the screen's commands opens, and a piece reads it.
    document = {'schema': 'argand.project.v2', 'name': 'Values', 'viewport': {'columns': 40, 'rows': 12}, 'background': '#101820',
                'story': 0, 'seconds': 4, 'commands': [{'op': 'define', 'path': '/ink', 'value': '#7fb2e5'}],
                'elements': [{'id': 'title', 'op': 'label', 'x': 1, 'y': 1, 'width': 30, 'height': 1,
                              'fields': {'text': 'a value', 'foreground': {'expression': {'path': '/ink'}}}}]}
    path = os.path.join(work, 'values.json')
    with open(path, 'w') as f:
        json.dump(document, f)
    run = subprocess.run([STUDIO, '--check-open', path], cwd=work, capture_output=True, text=True, env=ENV)
    expect(run.returncode == 0 and 'opened' in run.stdout, run.stdout + run.stderr)
    # The desk shows the screen's values to read, a file's control and bidi characters as their escapes.
    document['commands'].append({'op': 'define', 'path': '/odd', 'value': 'a\x1b[2Jb\u202ec'})
    with open(path, 'w') as f:
        json.dump(document, f)
    dump = os.path.join(work, 'values.cells')
    run = subprocess.run([STUDIO, '--size', '200x56', '--seconds', '1', '--dump', dump, path], cwd=work, capture_output=True, text=True, env=ENV)
    grid = cells(dump)
    width, height = size(grid)
    lines = [''.join(chr(grid.get((x, y), (32, 0, 0))[0] or 32) for x in range(width)) for y in range(height)]
    desk = '\n'.join(line[:60] for line in lines)
    expect(run.returncode == 0 and 'V A L U E S' in desk and '/ink  "#7fb2e5"' in desk, desk)
    expect('/odd  "a\\u001b[2Jb\\u202ec"' in desk and not any(ord(c) < 32 or 0x202a <= ord(c) <= 0x202e for c in desk if c != '\n'), desk)
    print('  ' + out.strip().split('\n')[-1])


def check_examples(work, out):
    """Every Gallery screen (apps/exhibits/ORDER) opens as an example: the scene takes it with its feed's formulas and
    the feed's commands while it plays, it draws, its saved project reads back the same, and its export writes, its
    feed with it."""
    expect(' 0 failed' in out and 'Gallery screens opened as examples' in out, out[-3000:])
    exports = os.path.join(work, 'exports')
    for screen_id in ('signal', 'orrery', 'tidewatch'):
        expect(os.path.exists(os.path.join(exports, screen_id, 'scene.json')), f'{screen_id} was not exported')
        expect(os.path.exists(os.path.join(exports, screen_id, 'feed', 'feed.c')), f'the export of {screen_id} does not carry its feed')
    expect(len(os.listdir(os.path.join(exports, 'signal', 'feed'))) == 5, 'the signal desk export does not carry its feed in five languages')
    print('  ' + out.strip().split('\n')[-1])


SCRIPT_STEPS = [{'advance': 0}, {'text': 'Hi'}, {'advance': 600000}, {'paste': ' there'}, {'advance': 1200000}, {'render': True},
                {'advance': 3000000}, {'text': ' late'}]


def script_document():
    """A screen with an editor that has the focus, and steps that type into it over time, as the Gallery's documents do."""
    return ([{'op': 'panel', 'id': 'screen', 'fill': '#101820'},
             {'op': 'editor', 'id': 'ed', 'parent': 'screen', 'text': ''},
             {'op': 'focus', 'id': 'ed'}] + SCRIPT_STEPS)


def prepare_gallery_script(work):
    """The Gallery document opened as a screen, saved as a project the session opens."""
    catalogue = gallery_values(work, 'typed', [('typed', script_document())])
    run = subprocess.run([STUDIO, '--check-gallery', catalogue], cwd=work, capture_output=True, text=True, env=ENV)
    said = run.stdout + run.stderr
    expect(run.returncode == 0 and re.search(r'^ok +typed ', said, re.M), said[-3000:])
    document = {'schema': 'argand.project.v2', 'name': 'Typed', 'viewport': {'columns': 40, 'rows': 8}, 'background': '#101820',
                'story': 0, 'seconds': 4, 'script': SCRIPT_STEPS,
                'elements': [{'id': 'screen', 'op': 'panel', 'x': 0, 'y': 0, 'width': 40, 'height': 8, 'fields': {'fill': '#101820'},
                              'parts': [{'op': 'editor', 'id': 'ed', 'parent': 'screen', 'text': ''}], 'data': {'focus': 'ed'}}]}
    with open(os.path.join(work, 'typed.argand.json'), 'w') as f:
        json.dump(document, f)


def check_gallery_script(work, out):
    """A Gallery document's steps that are not commands are the screen's script: the Stage plays them up to the playhead
    (typed by 1.5 s: 'Hi there', not yet ' late'), builds the scene again when the playhead goes back, and writes them
    after the commands when it exports. A step it cannot play is refused by name."""
    later = screen(cells(os.path.join(work, 'script-1.cells')))
    expect('Hi there' in later and 'late' not in later, f'played to 1.5 s the editor does not hold what was typed by then:\n{later}')
    start = screen(cells(os.path.join(work, 'script-0.cells')))
    expect('Hi' in start and 'there' not in start, f'put back to the start the editor holds more than was typed at time zero:\n{start}')
    exported = os.path.join(work, 'typed-export')
    run = subprocess.run([STUDIO, os.path.join(work, 'typed.argand.json'), '--export', exported], cwd=work, capture_output=True, text=True, env=ENV)
    expect(run.returncode == 0, run.stdout + run.stderr)
    with open(os.path.join(exported, 'scene.json')) as f:
        steps = json.load(f)['steps']
    expect(steps[-len(SCRIPT_STEPS):] == SCRIPT_STEPS and all('op' in step for step in steps[:-len(SCRIPT_STEPS)]),
           f'the export does not write the script after the commands: {steps[-10:]}')
    saved = project(exported, 'project.json')
    expect(saved.get('script') == SCRIPT_STEPS, f'the exported project does not keep the script: {saved.get("script")}')
    for program in ('c/main.c', 'rust/src/main.rs', 'go/main.go', 'python/main.py', 'typescript/main.ts'):
        back = os.path.join(work, 'typed-back-' + program.split('/')[0])
        run = subprocess.run([STUDIO, '--import', os.path.join(exported, program), '--export', back], cwd=work, capture_output=True,
                             text=True, env=ENV)
        expect(run.returncode == 0, run.stdout + run.stderr)
        expect(project(back, 'project.json').get('script') == SCRIPT_STEPS, f'{program}, imported, does not carry the script back')
    refused = gallery_values(work, 'clicked', [('clicked', script_document()[:3] + [{'click': [1, 1]}])])
    run = subprocess.run([STUDIO, '--check-gallery', refused], cwd=work, capture_output=True, text=True, env=ENV)
    said = run.stdout + run.stderr
    expect(run.returncode == 1 and re.search(r'^FAILED +clicked .*is not one of advance', said, re.M), said[-3000:])


def check_gallery_sample(work, out):
    listed = screen(cells(os.path.join(work, 'gallery-0.cells')))
    expect('GALLERY' in unspaced(listed) and 'FASHIONABLY LATE' in listed and 'TIDEWATCH' in listed, 'the samples sheet does not list the Gallery screens')
    shown = screen(cells(os.path.join(work, 'gallery-1.cells')))
    expect('FASHIONABLY' in unspaced(shown) and 'vertices' in shown, 'Fashionably Late did not open on the stage with its feed')
    doc = project(work, 'fashionably-late.argand.json')
    expect(doc.get('feed') == 'orrery', f'the saved screen does not keep its feed: {doc.get("feed")}')
    root = doc['elements'][0]
    expect(root['id'] == 'screen' and len(root.get('parts', [])) > 12, f'Fashionably Late is not one piece with all its parts: {root["id"]}, {len(root.get("parts", []))}')


# ---- models from OBJ files ------------------------------------------------

def prepare_models(work):
    """The files the session reads: a small coloured cube, a generated sphere of 3072 faces far from the origin,
    and the ways a file can be bad."""
    sys.path.insert(0, HERE)
    import models
    with open(os.path.join(work, 'cube.obj'), 'w', newline='') as f:
        f.write(models.small())
    text, faces = models.sphere()
    with open(os.path.join(work, 'sphere.obj'), 'w') as f:
        f.write(text)
    for name, (body, _) in models.BAD.items():
        with open(os.path.join(work, name), 'w') as f:
            f.write(body)
    os.makedirs(os.path.join(work, 'folder.obj'), exist_ok=True)
    with open(os.path.join(work, 'huge.obj'), 'wb') as f:
        f.write(b'v 0 0 0\n' * (7 * 1024 * 1024 // 8 + 1))


MODEL_REFUSALS = [('broken.obj', 'OBJ line 5: a face names a vertex'), ('faceless.obj', 'has no faces'),
                  ('empty.obj', 'is empty'), ('folder.obj', 'is a folder, not a file'),
                  ('missing.obj', 'Cannot read'), ('huge.obj', 'files up to 6 MiB')]


def script_models(source):
    lines = ['# size 170x50', '# A Model from the shelf takes cube.obj from its desk row; with nothing selected, a pasted',
             '# path (as a terminal sends a dragged file) makes a second Model of sphere.obj. Then every bad file.',
             'wait 200', 'key /', 'text Model', 'key enter', 'wait 300',
             'click-on from an OBJ file', 'wait 100', 'text cube.obj', 'key enter', 'wait 600', 'dump cube.cells',
             'drag 113 22 97 15 200', 'wait 100', 'key escape', 'key escape', 'wait 200',
             "paste '" + "sphere.obj" + "'", 'wait 600', 'dump sphere-read.cells', 'drag 113 22 129 30 200', 'wait 600', 'dump sphere.cells']
    for name, _ in MODEL_REFUSALS:
        lines += [f'paste {name}', 'wait 150', f'dump refused-{name}.cells']
    lines += FIRST_SAVE + ['wait 100']
    return '\n'.join(lines) + '\n'


def stage_glyphs(grid, left=40):
    """Cells with a glyph on the stage, right of the bar."""
    return sum(1 for (x, y), (c, _, _) in grid.items() if x >= left and 4 <= y < 44 and c not in (32, 0x2580))


def check_models(work, out):
    import base64
    status = lambda name: text(cells(os.path.join(work, name)), size(cells(os.path.join(work, name)))[1] - 1)
    expect('cube.obj: 8 vertices, 6 faces' in status('cube.cells'), f'the cube did not load: {status("cube.cells")}')
    # What was read is said until the next thing is done: the drag after it says where the model is.
    expect('sphere.obj: 3136 vertices, 3072 faces' in status('sphere-read.cells'), f'the sphere did not load: {status("sphere-read.cells")}')
    expect(re.search(r'modelview2 is at \d+,\d+ now', status('sphere.cells')), f'the drag did not say where the sphere is: {status("sphere.cells")}')
    cube, sphere = cells(os.path.join(work, 'cube.cells')), cells(os.path.join(work, 'sphere.cells'))
    expect(stage_glyphs(cube) > 60, f'the cube draws {stage_glyphs(cube)} cells')
    # The sphere was dragged to the lower right of the canvas: it draws there, in braille.
    below = sum(1 for (x, y), (c, _, _) in sphere.items() if x >= 100 and 20 <= y < 44 and 0x2800 < c <= 0x28ff)
    expect(below > 40, f'the sphere draws {below} cells where it was placed')
    colours = {fg for (x, y), (c, fg, _) in cube.items() if x >= 40 and 4 <= y < 44 and 0x2800 <= c <= 0x28ff}
    expect(len(colours) > 8, f'the cube shows {len(colours)} colours, not its vertex colours')
    for name, says in MODEL_REFUSALS:
        line = status(f'refused-{name}.cells')
        expect(says in line, f'{name}: the status says "{line.strip()}", not "{says}"')
    doc = project(work)
    models = [e for e in doc['elements'] if e['op'] == 'model-view']
    expect(len(models) == 2, f'{len(models)} models were saved')
    for model, name in zip(models, ('cube.obj', 'sphere.obj')):
        expect(model['fields'].get('distance') == 0, f'{model["id"]}: the camera does not fit (distance {model["fields"].get("distance")})')
        mesh = next((p for p in model.get('parts', []) if p.get('id') == model['fields']['mesh']), None)
        expect(mesh and 'objBase64' in mesh and 'obj' not in mesh, f'{model["id"]}: no objBase64 mesh part: {mesh and list(mesh)}')
        with open(os.path.join(work, name), 'rb') as f:
            expect(base64.b64decode(mesh['objBase64']) == f.read(), f'{model["id"]}: the saved mesh is not {name}')
    # Every export carries it: the scene document holds the file, and the C program draws Argand Stage's frame.
    saved = os.path.join(library(work), 'untitled.argand.json')
    target = os.path.join(work, 'export')
    step([STUDIO, saved, '--export', target], work, ENV, 'export')
    with open(os.path.join(target, 'scene.json')) as f:
        expect(f.read().count('objBase64') == 2, 'the exported scene document does not hold both meshes')
    for language in ('rust', 'go', 'python', 'typescript'):
        main = {'rust': 'rust/src/main.rs', 'go': 'go/main.go', 'python': 'python/main.py', 'typescript': 'typescript/main.ts'}[language]
        with open(os.path.join(target, main)) as f:
            expect(f.read().count('objBase64') == 2, f'the {language} program does not hold both meshes')
    if PREFIX:
        studio_cells = os.path.join(work, 'models-studio.cells')
        step([STUDIO, saved, '--scene-dump', studio_cells, '--scene-seconds', '1.5'], work, ENV, 'Argand Stage frame')
        command, _ = build_c(None, target, dict(ENV))
        got = os.path.join(work, 'models-c.cells')
        step(command + ['--seconds', '1.5', '--dump', got], target, ENV, 'the C program')
        with open(studio_cells) as a, open(got) as b:
            expect(a.read() == b.read(), 'the exported C program does not draw Argand Stage\'s frame of the models')


# ---- pictures from PNG, JPEG and GIF files ---------------------------------

def png_file(width, height, pixel, says=None):
    """A PNG of the pixels a function gives; `says` is another size for its header."""
    import struct, zlib
    chunk = lambda kind, data: struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))
    rows = b''.join(b'\0' + b''.join(bytes(pixel(x, y)) for x in range(width)) for y in range(height))
    return b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', *(says or (width, height)), 8, 6, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(rows)) + chunk(b'IEND', b'')


def prepare_photos(work):
    """The Postcard's photograph, the shelf's GIF, a tall piece of pixel art, and the ways a file can be bad."""
    apps = os.path.dirname(os.path.dirname(HERE))
    with open(os.path.join(apps, 'exhibits', 'postcard', 'scene.json'), encoding='utf-8') as f:
        photo = base64.b64decode(next(s for s in json.load(f)['steps'] if s['id'] == 'harbour')['base64'])
    with open(os.path.join(apps, 'studio', 'starters.json'), encoding='utf-8') as f:
        film = base64.b64decode(next(s for s in json.load(f) if s['label'] == 'Moving picture')['parts'][0]['base64'])
    art = png_file(8, 16, lambda x, y: (255, 0, 0, 255) if y < 8 else (0, 0, 255, 255))
    for name, data in (('harbour.jpg', photo), ('film.GIF', film), ('my art.png', art), ('half.jpeg', photo[:len(photo) // 2]), ('words.jpg', b'Dear terminal'),
                       ('empty.gif', b''), ('vast.png', png_file(1, 1, lambda x, y: (0, 0, 0, 0), (60000, 60000))), ('huge.png', art + bytes(7 << 20))):
        with open(os.path.join(work, name), 'wb') as f:
            f.write(data)


PHOTO_REFUSALS = [('words.jpg', 'words.jpg: This is not a PNG, JPEG or GIF file.'), ('empty.gif', 'empty.gif is empty'), ('vast.png', 'The picture is 60000 by 60000 pixels; at most'),
                  ('huge.png', 'files up to 6 MiB'), ('missing.png', 'Cannot read missing.png')]


def script_photos(source):
    lines = ['# size 170x50', '# A dropped photograph becomes a Picture in its shape; the next file goes into the one that is selected, by a drop or',
             '# by its desk row; with nothing selected it becomes a second one. Then every bad file, and an image of the screen\'s own.',
             'wait 200', 'paste harbour.jpg', 'wait 400', 'dump photo-placed.cells', 'paste film.GIF', 'wait 400', 'dump photo-film.cells',
             'click-on from an image file', 'wait 100', 'text half.jpeg', 'key enter', 'wait 400', 'dump photo-half.cells', 'paste harbour.jpg', 'wait 300', 'key escape', 'key escape', 'wait 200',
             "paste 'my art.png'", 'wait 400', 'dump photo-art.cells']
    for name, _ in PHOTO_REFUSALS:
        lines += [f'paste {name}', 'wait 150', f'dump photo-refused-{name}.cells']
    lines += ['key escape', 'key escape', 'wait 200', 'click-on DETAILS', 'wait 200', 'click-on + new resource', 'wait 300', 'text image', 'key enter', 'wait 300', 'dump photo-resource.cells',
              'paste film.GIF', 'wait 400', 'dump photo-own.cells']
    return '\n'.join(lines + FIRST_SAVE + ['wait 100']) + '\n'


def check_photos(work, out):
    grid = lambda name: cells(os.path.join(work, f'photo-{name}.cells'))
    status = lambda name: text(grid(name), size(grid(name))[1] - 1)
    for name, says in (('placed', 'harbour.jpg: 480 by 300 pixels'), ('film', 'film.GIF: 8 frames of 96 by 60 pixels'), ('art', 'my art.png: 8 by 16 pixels'),
                       ('half', 'half.jpeg: 480 by 300 pixels'), ('own', 'film.GIF: 8 frames of 96 by 60 pixels')):
        expect(says in status(name), f'{name}: the status says "{status(name).strip()}", not "{says}"')
    expect('part of the picture is missing' in status('half'), f'half a file is taken without a word: {status("half")}')
    for name, says in PHOTO_REFUSALS:
        line = status(f'refused-{name}')
        expect(says in line, f'{name}: the status says "{line.strip()}", not "{says}"')
    # The stage shows it: warm sky over a dark sea, and the art red above blue.
    colours = lambda name: [c for (x, y), (_, *both) in grid(name).items() if x >= 50 and 8 <= y < 40 for c in both]
    count = lambda name, wanted: sum(c in wanted for c in colours(name))
    expect(len(set(colours('placed'))) > 200, f'the photograph shows {len(set(colours("placed")))} colours')
    expect(count('art', (0xff0000,)) > 200 and count('art', (0x0000ff,)) > 200, f'the art is not on the stage: {count("art", (0xff0000,))} red, {count("art", (0x0000ff,))} blue')
    doc = project(work)
    pictures = [e for e in doc['elements'] if e['op'] == 'image-view']
    expect(len(pictures) == 2, f'{len(pictures)} pictures were saved')
    for picture, name, height in zip(pictures, ('harbour.jpg', 'my art.png'), (10, 28)):
        image = next((p for p in picture.get('parts', []) if p.get('id') == picture['fields']['image']), None)
        with open(os.path.join(work, name), 'rb') as f:
            expect(image and base64.b64decode(image.get('base64', '')) == f.read(), f'{picture["id"]}: the saved image is not {name}: {image and list(image)}')
        expect(picture['height'] == height and 'fit' not in picture['fields'], f'{picture["id"]} is {picture["width"]}x{picture["height"]} with {picture["fields"]}')
    own = [c for c in doc['commands'] if c['op'] == 'image']
    with open(os.path.join(work, 'film.GIF'), 'rb') as f:
        expect(len(own) == 1 and base64.b64decode(own[0].get('base64', '')) == f.read() and not {'size', 'pixels'} & set(own[0]), f'the screen\'s own image is not the file: {[list(o) for o in own]}')
    saved, target = os.path.join(library(work), 'untitled.argand.json'), os.path.join(work, 'export')
    step([STUDIO, saved, '--export', target], work, ENV, 'export')
    for main in ('scene.json', 'rust/src/main.rs', 'go/main.go', 'python/main.py', 'typescript/main.ts'):
        with open(os.path.join(target, main), encoding='utf-8') as f:
            expect(f.read().count('base64') >= 3, f'{main} does not hold the three images')
    if PREFIX:
        drawn, got = os.path.join(work, 'photos-studio.cells'), os.path.join(work, 'photos-c.cells')
        step([STUDIO, saved, '--scene-dump', drawn, '--scene-seconds', '1.5'], work, ENV, 'Argand Stage frame')
        command, _ = build_c(None, target, dict(ENV))
        step(command + ['--seconds', '1.5', '--dump', got], target, ENV, 'the C program')
        with open(drawn) as a, open(got) as b:
            expect(a.read() == b.read(), 'the exported C program does not draw Argand Stage\'s frame of the pictures')
    print('  a photograph, a film and pixel art from their files; half a file says so, five bad ones say why; the exports carry them')


# ---- TheDraw fonts by their path in the tdfiglet collection --------------------

class Mirror:
    """A local stand-in for GitHub's raw file host: serves a directory, counting the requests, so no test needs
    the network."""
    def __init__(self, root):
        import http.server, threading
        self.requests = []
        mirror = self

        class Handler(http.server.SimpleHTTPRequestHandler):
            def __init__(self, *args, **kwargs):
                super().__init__(*args, directory=root, **kwargs)

            def log_message(self, *args):
                mirror.requests.append(self.path)

        self.server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Handler)
        self.port = self.server.server_address[1]
        threading.Thread(target=self.server.serve_forever, daemon=True).start()

    def close(self):
        self.server.shutdown()
        self.server.server_close()


MIRROR = None


def prepare_fonts(work):
    global MIRROR
    sys.path.insert(0, HERE)
    import fonts_synthetic
    with open(os.path.join(work, 'lab.tdf'), 'wb') as f:
        f.write(fonts_synthetic.tdf_file('Lab'))
    for folder, name, title in (('mirror/fonts', 'fraktur.tdf', 'Fraktur'), ('mirror/unused-fonts', 'fa!-#2.tdf', 'Hash'),
                                ('clone/fonts', '1911.tdf', 'Clone')):
        os.makedirs(os.path.join(work, folder), exist_ok=True)
        with open(os.path.join(work, folder, name), 'wb') as f:
            f.write(fonts_synthetic.tdf_file(title))
    MIRROR = Mirror(os.path.join(work, 'mirror'))
    ENV['ARGAND_TDFIGLET_URL'] = f'http://127.0.0.1:{MIRROR.port}/'


FONT_SESSION = [
    # A file on disk, pasted as a terminal pastes a dragged one.
    ('paste lab.tdf', 'made from'),
    # A collection path, fetched once from the mirror (a name with # in it is sent as %23) and kept.
    ('paste unused-fonts/fa!-#2.tdf', 'unused-fonts/fa!-#2.tdf read into'),
    # One the collection does not have.
    ('paste fonts/no-such-font.tdf', 'The tdfiglet collection has no fonts/no-such-font.tdf'),
]


def script_fonts(source):
    lines = ['# size 170x50', '# TheDraw fonts: a file, collection paths fetched from a local mirror, the searchable list.', 'wait 200']
    for k, (step_text, _) in enumerate(FONT_SESSION):
        # Nothing selected: each makes a font of its own.
        lines += ['key escape', 'key escape', 'wait 100', step_text, 'wait 300', f'dump font-{k}.cells']
    # The font made from lab.tdf is selected: its desk offers the collection, searchable; fraktur is picked.
    lines += ['key escape', 'wait 100', 'paste lab.tdf', 'wait 300', 'click-on from tdfiglet\'s fonts', 'wait 300',
              'text fraktur', 'wait 300', 'dump font-list.cells', 'key enter', 'wait 400', 'dump font-picked.cells',
              # Again: now from the cache, with no request to the mirror.
              'paste fonts/fraktur.tdf', 'wait 300', 'dump font-cached.cells'] + FIRST_SAVE + ['wait 100']
    return '\n'.join(lines) + '\n'


def session(work, name, lines, env):
    path = os.path.join(work, name + '.script')
    with open(path, 'w') as f:
        f.write('\n'.join(lines) + '\n')
    run = subprocess.run([STUDIO, '--size', '170x50', '--script', path], cwd=work, env=env, capture_output=True, text=True, timeout=patient(300))
    expect(run.returncode == 0, f'{name}: Argand Stage exited with {run.returncode}: {run.stderr[-800:]}')
    grid = cells(os.path.join(work, name + '.cells'))
    return text(grid, size(grid)[1] - 1)


def check_fonts(work, out):
    import base64
    sys.path.insert(0, HERE)
    import fonts_synthetic
    try:
        status = lambda name: text(cells(os.path.join(work, name)), size(cells(os.path.join(work, name)))[1] - 1)
        for k, (step_text, says) in enumerate(FONT_SESSION):
            line = status(f'font-{k}.cells')
            expect(says in line, f'"{step_text}": the status says "{line.strip()}", not "{says}"')
        listed = screen(cells(os.path.join(work, 'font-list.cells')))
        expect('fonts/fraktur.tdf' in listed and 'unused-fonts/fraktur2.tdf' in listed, 'the searchable list does not show the fraktur fonts')
        expect('fonts/1911.tdf' not in listed, 'the list is not filtered by what was typed')
        expect('fonts/fraktur.tdf read into' in status('font-picked.cells'), f'picking fraktur: {status("font-picked.cells").strip()}')
        expect('fonts/fraktur.tdf read into' in status('font-cached.cells'), f'fraktur again: {status("font-cached.cells").strip()}')
        fetched = [r for r in MIRROR.requests if 'fraktur' in r]
        expect(len(fetched) == 1, f'fraktur was requested {len(fetched)} times: the cache is not used')
        expect(any('%23' in r for r in MIRROR.requests), f'the # in a name was not sent as %23: {MIRROR.requests}')
        cache = os.path.join(work, 'data', 'argand', 'tdfiglet', 'fonts', 'fraktur.tdf')
        expect(os.path.exists(cache), 'the fetched font is not kept in the data directory')
        # The saved project holds the fonts, and remembers where each came from; the export README names them.
        doc = project(work)
        fonts = [c for c in doc['commands'] if c.get('op') == 'tdf-font']
        expect(len(fonts) == 3, f'{len(fonts)} fonts were saved, not 3')
        payloads = {base64.b64decode(c['base64']) for c in fonts}
        for title in ('Lab', 'Hash', 'Fraktur'):
            expect(fonts_synthetic.tdf_file(title) in payloads, f'the saved project lacks the {title} font')
        sources = {s['id']: s['from'] for s in doc.get('sources', [])}
        expect(any('unused-fonts/fa!-#2.tdf from the tdfiglet collection' in v for v in sources.values()), f'sources: {sources}')
        saved = os.path.join(library(work), 'untitled.argand.json')
        target = os.path.join(work, 'export')
        step([STUDIO, saved, '--export', target], work, ENV, 'export')
        with open(os.path.join(target, 'README.md')) as f:
            readme = f.read()
        expect('fonts/fraktur.tdf from the tdfiglet collection, https://github.com/arf-io/tdfiglet/blob/master/fonts/fraktur.tdf' in readme,
               'the export README does not name the font\'s source')
        # A clone named by ARGAND_TDFIGLET is read without the network.
        before = len(MIRROR.requests)
        env = dict(ENV, ARGAND_TDFIGLET=os.path.join(work, 'clone'))
        line = session(work, 'clone', ['wait 200', 'paste fonts/1911.tdf', 'wait 300', 'dump clone.cells'], env)
        expect('fonts/1911.tdf read into' in line and len(MIRROR.requests) == before, f'from the clone: {line.strip()}')
        line = session(work, 'clone-missing', ['wait 200', 'paste fonts/fraktur.tdf', 'wait 300', 'dump clone-missing.cells'], env)
        expect('has no fonts/fraktur.tdf' in line, f'missing from the clone: {line.strip()}')
        # No curl, and no network: each says so.
        fresh = dict(ENV, XDG_DATA_HOME=os.path.join(work, 'data2'), PATH=os.path.join(work, 'nothing'))
        line = session(work, 'no-curl', ['wait 200', 'paste fonts/fraktur.tdf', 'wait 300', 'dump no-curl.cells'], fresh)
        expect('There is no curl on this machine' in line, f'without curl: {line.strip()}')
        fresh = dict(ENV, XDG_DATA_HOME=os.path.join(work, 'data3'), ARGAND_TDFIGLET_URL='http://127.0.0.1:9/')
        line = session(work, 'offline', ['wait 200', 'paste fonts/fraktur.tdf', 'wait 300', 'dump offline.cells'], fresh)
        expect('Could not reach 127.0.0.1:9' in line, f'without a network: {line.strip()}')
        line = session(work, 'escape', ['wait 200', 'paste fonts/../../etc/x.tdf', 'wait 300', 'dump escape.cells'], ENV)
        expect('Cannot read' in line and len(MIRROR.requests) == before, f'a path leaving the collection: {line.strip()}')
    finally:
        MIRROR.close()


# ---- exports, built and run in each language ---------------------------------

SKIP = 77           # ctest SKIP_RETURN_CODE: a language whose toolchain is not here
EXPORT_SECONDS = 2.5


class Skipped(Exception):
    pass


def tool(name):
    found = shutil.which(name)
    if not found:
        raise Skipped(f'no {name} on PATH')
    return found


def step(command, cwd, env, what, timeout=1800):
    run = subprocess.run(command, cwd=cwd, env=env, capture_output=True, text=True, timeout=patient(timeout))
    expect(run.returncode == 0, f'{what} failed ({run.returncode}):\n{run.stdout[-3000:]}{run.stderr[-3000:]}')
    return run


def dump_cells(path):
    """The lines of a dump, and how many cells hold a glyph."""
    with open(path) as f:
        lines = f.read().splitlines()
    return lines, sum(1 for line in lines if line.split()[2] != '32')


def link(there, here):
    """A program that is built again finds the link of the first time."""
    if not os.path.islink(here):
        os.symlink(there, here)


def build_c(root, target, env):
    build = os.path.join(target, 'c', 'build')
    step(['cmake', '-S', os.path.join(target, 'c'), '-B', build, f'-DCMAKE_PREFIX_PATH={PREFIX}'], None, env, 'cmake configure')
    # A test changes main.c and builds again: make 3.81, which macOS has, sees no change within one second.
    step(['cmake', '--build', build, '--clean-first'], None, env, 'cmake build')
    name = next(f for f in os.listdir(build) if os.access(os.path.join(build, f), os.X_OK) and os.path.isfile(os.path.join(build, f)))
    return [os.path.join(build, name)], None


def build_rust(root, target, env):
    cargo = tool('cargo')
    crate = os.path.join(target, 'rust')
    link(os.path.join(root, 'bindings', 'rust'), os.path.join(crate, 'argand-0.6.0'))
    # The binding's own lock, so an offline build finds every dependency already fetched.
    shutil.copy(os.path.join(root, 'bindings', 'rust', 'Cargo.lock'), os.path.join(crate, 'Cargo.lock'))
    cache = os.environ.get('ARGAND_STUDIO_TEST_CARGO_TARGET') or os.path.join(os.path.dirname(STUDIO), 'export-cargo')
    # The session's HOME is a fresh directory: cargo and rustup keep their offline caches in the real one.
    home = os.environ.get('HOME', '')
    env = dict(env, ARGAND_SDK_PREFIX=PREFIX, CARGO_TARGET_DIR=cache,
               CARGO_HOME=os.environ.get('CARGO_HOME', os.path.join(home, '.cargo')),
               RUSTUP_HOME=os.environ.get('RUSTUP_HOME', os.path.join(home, '.rustup')))
    built = subprocess.run([cargo, 'build', '--offline', '--manifest-path', os.path.join(crate, 'Cargo.toml')], env=env,
                           capture_output=True, text=True, timeout=patient(1800))
    if built.returncode and 'offline' in built.stderr and ('no matching package' in built.stderr or 'failed to download' in built.stderr):
        raise Skipped('the binding\'s crates are not in the offline cargo cache (build bindings/rust once with the network)')
    expect(built.returncode == 0, f'cargo build failed ({built.returncode}):\n{built.stdout[-3000:]}{built.stderr[-3000:]}')
    with open(os.path.join(crate, 'Cargo.toml')) as f:
        name = next(line.split('"')[1] for line in f if line.startswith('name = '))
    return [os.path.join(cache, 'debug', name)], env


def build_go(root, target, env):
    go = tool('go')
    module = os.path.join(target, 'go')
    binding = os.path.join(root, 'bindings', 'go')
    cache = os.environ.get('ARGAND_STUDIO_TEST_GOCACHE') or os.path.join(os.path.dirname(STUDIO), 'export-gocache')
    env = dict(env, GOFLAGS='-mod=mod', GOPROXY='off', GOCACHE=cache, GOTOOLCHAIN='local')
    step([go, 'mod', 'edit', f'-replace=github.com/arf-io/argand/bindings/go={binding}'], module, env, 'go mod edit')
    config = step([go, 'run', './cmd/argand-config', '-prefix', PREFIX, '-components', 'posix_host,graph,spatial,simulation'],
                  binding, env, 'argand-config').stdout
    for line in config.splitlines():
        if line.startswith('export ') and '=' in line:
            key, value = line[7:].split('=', 1)
            env[key] = value.strip().strip("'\"")
    args = [go, 'build', '-tags', env.get('ARGAND_GO_TAGS', '')]
    if sys.platform == 'darwin':
        args.append('-ldflags=-extldflags=-Wl,-no_warn_duplicate_libraries')
    step(args + ['-o', 'program', '.'], module, env, 'go build')
    gofmt = shutil.which('gofmt')
    if gofmt:
        unformatted = step([gofmt, '-l', '.'], module, env, 'gofmt').stdout.split()
        expect(not unformatted, f'gofmt would change {unformatted}')
    return [os.path.join(module, 'program')], env


def build_python(root, target, env):
    """A Python with the binding: ARGAND_STUDIO_TEST_PYTHON, or a wheel built here when this Python can build one."""
    python = os.environ.get('ARGAND_STUDIO_TEST_PYTHON')
    if not python:
        probe = subprocess.run([sys.executable, '-c', 'import cffi, setuptools, wheel'], capture_output=True)
        if probe.returncode:
            raise Skipped('no Python with the argand binding (set ARGAND_STUDIO_TEST_PYTHON) and none with cffi, '
                          'setuptools and wheel to build it')
        venv = os.path.join(target, 'venv')
        step([sys.executable, '-m', 'venv', '--system-site-packages', venv], None, env, 'venv')
        python = os.path.join(venv, 'bin', 'python')
        wheels = os.path.join(target, 'wheels')
        build_env = dict(env, ARGAND_SDK_PREFIX=PREFIX, ARGAND_PYTHON_COMPONENTS='posix_host,graph,spatial,simulation')
        step([python, '-m', 'pip', 'wheel', os.path.join(root, 'bindings', 'python'), '--no-deps', '--no-build-isolation',
              '--no-index', '--wheel-dir', wheels], None, build_env, 'pip wheel')
        step([python, '-m', 'pip', 'install', '--no-deps', '--no-index'] + [os.path.join(wheels, w) for w in os.listdir(wheels)],
             None, env, 'pip install')
    probe = subprocess.run([python, '-c', 'from argand.scene import SceneFeeds'], capture_output=True, text=True, env=env)
    if probe.returncode:
        raise Skipped(f'{python} has no argand binding with SceneFeeds: {probe.stderr.strip()[-200:]}')
    return [python, os.path.join(target, 'python', 'main.py')], None


def build_typescript(root, target, env):
    node = tool('node')
    binding = os.path.join(root, 'bindings', 'typescript')
    wasm = os.path.join(binding, 'dist', 'argand.wasm')
    if not os.path.exists(wasm) or not os.path.exists(os.path.join(binding, 'dist', 'index.js')):
        raise Skipped('the TypeScript binding is not built (npm run build in bindings/typescript)')
    with open(os.path.join(binding, 'dist', 'scene.js')) as f:
        if 'createFeeds' not in f.read():
            raise Skipped('the TypeScript binding was built before Scene.createFeeds: rebuild it')
    scope = os.path.join(target, 'typescript', 'node_modules', '@arf-io')
    os.makedirs(scope, exist_ok=True)
    link(binding, os.path.join(scope, 'argand'))
    place = os.path.join(target, 'typescript')
    if subprocess.run([node, '-e', 'process.exit(process.features.typescript ? 0 : 1)'], env=ENV).returncode == 0:
        return [node, os.path.join(place, 'main.ts')], None
    # A Node before 22.18 does not read types: they are taken out with the binding's own compiler, and nothing else is changed.
    if not os.path.exists(os.path.join(binding, 'node_modules', 'typescript', 'package.json')):
        raise Skipped('this Node reads no TypeScript and the binding has no compiler (npm ci in bindings/typescript)')
    made = os.path.join(place, 'made')
    os.makedirs(made, exist_ok=True)
    step([node, '-e', TYPES_OUT, binding, place, made], place, ENV, 'the types out of the program')
    return [node, os.path.join(made, 'main.js')], None


TYPES_OUT = """
const { readdirSync, readFileSync, writeFileSync } = require('node:fs');
const [binding, from, to] = process.argv.slice(1);
const ts = require(`${binding}/node_modules/typescript`);
writeFileSync(`${to}/package.json`, '{"type": "module"}');
for (const name of readdirSync(from).filter(n => n.endsWith('.ts'))) {
  const compilerOptions = { module: ts.ModuleKind.ESNext, target: ts.ScriptTarget.ES2022, rewriteRelativeImportExtensions: true, verbatimModuleSyntax: true };
  writeFileSync(`${to}/${name.slice(0, -3)}.js`, ts.transpileModule(readFileSync(`${from}/${name}`, 'utf8'), { compilerOptions, fileName: name }).outputText);
}
"""


BUILDERS = {'c': build_c, 'rust': build_rust, 'go': build_go, 'python': build_python, 'typescript': build_typescript}


def export_language(work, source, language):
    """Export the Operations sample and a screen made by a script, build the program in one language, run it
    headless for EXPORT_SECONDS and require its frame to be Argand Stage's own, cell for cell."""
    root = os.path.abspath(os.path.join(source, '..', '..', '..'))
    expect(PREFIX, 'run.py needs --prefix (the installed SDK) for the export tests')
    # The screen made by hand: placed with the shelf and saved by a scripted session.
    session = subprocess.run([STUDIO, '--size', '170x50', '--script', os.path.join(source, 'export.script')],
                             cwd=work, env=ENV, capture_output=True, text=True, timeout=patient(600))
    expect(session.returncode == 0, f'the scripted session failed:\n{session.stdout}{session.stderr}')
    made = os.path.join(library(work), 'untitled.argand.json')
    if not os.path.exists(made):
        made = os.path.join(work, 'untitled.argand.json')
    expect(os.path.exists(made), 'the scripted session saved nothing')
    with open(made) as f:
        ops = [e['op'] for e in json.load(f)['elements']]
    expect(sorted(ops) == ['content', 'panel-mesh', 'prompt', 'shade'], f'the scripted screen holds {ops}')
    projects = {'operations': ['--sample', 'operations'], 'made': [made]}
    for name, args in projects.items():
        target = os.path.join(work, f'{name}-{language}')
        step([STUDIO] + args + ['--export', target], work, ENV, f'{name}: export')
        studio_cells = os.path.join(work, f'{name}-studio.cells')
        if not os.path.exists(studio_cells):
            step([STUDIO] + args + ['--scene-dump', studio_cells, '--scene-seconds', str(EXPORT_SECONDS)], work, ENV, f'{name}: Argand Stage frame')
            early = os.path.join(work, f'{name}-studio-early.cells')
            step([STUDIO] + args + ['--scene-dump', early, '--scene-seconds', '0.5'], work, ENV, f'{name}: Argand Stage early frame')
            want, drawn = dump_cells(studio_cells)
            columns = max(int(line.split()[0]) for line in want) + 1
            expect(drawn >= columns, f'{name}: Argand Stage frame draws only {drawn} cells')
            expect(dump_cells(early)[0] != want, f'{name}: Argand Stage frame does not change between 0.5 and {EXPORT_SECONDS} s')
        command, env = BUILDERS[language](root, target, dict(ENV))
        env = env or ENV
        got = os.path.join(work, f'{name}-{language}.cells')
        step(command + ['--seconds', str(EXPORT_SECONDS), '--fps', '30', '--dump', got], target, env, f'{name}: the {language} program', 900)
        want_lines, _ = dump_cells(studio_cells)
        got_lines, drawn = dump_cells(got)
        if got_lines != want_lines:
            diff = [(a, b) for a, b in zip(want_lines, got_lines) if a != b]
            raise Failure(f'{name}: the {language} frame differs from Argand Stage in {len(diff) + abs(len(want_lines) - len(got_lines))} '
                          f'cells; first: Argand Stage {diff[0][0] if diff else "-"} / {language} {diff[0][1] if diff else "-"}')
        # Bad input is refused, not guessed at.
        bad = subprocess.run(command + ['--fps', '0', '--dump', got + '.bad'], cwd=target, env=env, capture_output=True, text=True, timeout=patient(300))
        expect(bad.returncode == 2 and not os.path.exists(got + '.bad'), f'{name}: the {language} program took --fps 0 ({bad.returncode})')
        bad = subprocess.run(command + ['--frobnicate'], cwd=target, env=env, capture_output=True, text=True, timeout=patient(300))
        expect(bad.returncode == 2, f'{name}: the {language} program took an unknown option ({bad.returncode})')
        print(f'  {name}: {language} frame at {EXPORT_SECONDS} s identical to Argand Stage\'s ({len(got_lines)} cells, {drawn} with a glyph)')
    # The same program in a terminal: what is typed arrives, once.
    target = os.path.join(work, f'typing-{language}')
    step([STUDIO, typing_project(work), '--export', target], work, ENV, 'typing: export')
    command, env = BUILDERS[language](root, target, dict(ENV))
    type_into(command, target, env or ENV, f'the {language} program')
    type_into(command, target, env or ENV, f'the {language} program, typed into before its first picture', early=True)
    print(f'  typing: the {language} program in a terminal shows what was typed, each letter once, in both kinds of field')
    # A screen with a script, as a Gallery document has one: the program types and pastes what Argand Stage does, when
    # it does, text that needs escaping in every language included.
    scripted = scripted_project(work)
    target = os.path.join(work, f'scripted-{language}')
    step([STUDIO, scripted, '--export', target], work, ENV, 'scripted: export')
    want = os.path.join(work, 'scripted-studio.cells')
    step([STUDIO, scripted, '--scene-dump', want, '--scene-seconds', str(EXPORT_SECONDS), '--scene-fps', '30'], work, ENV,
         'scripted: Argand Stage frame')
    shown = dump_rows(dump_cells(want)[0])
    expect(EXPORTED_TYPED in shown and 'late' not in shown, f'scripted: Argand Stage at {EXPORT_SECONDS} s does not show what was typed by then:\n{shown}')
    command, env = BUILDERS[language](root, target, dict(ENV))
    got = os.path.join(work, f'scripted-{language}.cells')
    step(command + ['--seconds', str(EXPORT_SECONDS), '--fps', '30', '--dump', got], target, env or ENV, f'scripted: the {language} program', 900)
    expect(dump_cells(got)[0] == dump_cells(want)[0],
           f'scripted: the {language} frame is not Argand Stage\'s:\n{dump_rows(dump_cells(got)[0])}\nArgand Stage:\n{shown}')
    print(f'  scripted: the {language} program types and pastes what Argand Stage does, by {EXPORT_SECONDS} s')


# ---- the programs of the documentation ------------------------------------------

# A look of each kind of part: bars on a clock, a prompt over stars, a model, a graph, and a window with a rule, in a look
# of its own.
PAGE_LOOKS = ('bar-chart/equalizer', 'prompt/nebula', 'model/turning-knot', 'graph/graph', 'window-opening/genie:half-block:copper')
PAGE_SECONDS = 1.5


def guide_block(root, heading, kind):
    """The one block of this kind under a heading of docs/RUN-A-SCREEN.md: what a reader copies."""
    import re
    with open(os.path.join(root, 'docs', 'RUN-A-SCREEN.md')) as f:
        text = f.read()
    part = text.split(f'\n## {heading}\n', 1)[1].split('\n## ', 1)[0]
    found = re.findall(rf'^```{kind}\n(.*?)^```', part, re.M | re.S)
    expect(len(found) >= 1, f'the guide has no {kind} under {heading}')
    return found[0]


def page_language(work, source, language):
    """The code on a component's page, put together as docs/RUN-A-SCREEN.md says, draws what the page shows: argand-play's
    cells for the same document, every one."""
    root = os.path.abspath(os.path.join(source, '..', '..', '..'))
    expect(PREFIX and PLAY, 'run.py needs --prefix (the installed SDK) and --play (argand-play) for the documentation\'s programs')
    out = os.path.join(work, 'pages')
    step([tool('node'), os.path.join(root, 'site', 'programs.mjs'), out] + list(PAGE_LOOKS), work, dict(ENV, ARGAND_PLAY=PLAY), 'site/programs.mjs')
    runtime = {'c': 'apps/players/c/argand_app.h', 'rust': 'apps/studio/export/rust/argand_app.rs', 'go': 'apps/studio/export/go/argand_app.go',
               'python': 'apps/studio/export/python/argand_app.py', 'typescript': 'apps/studio/export/typescript/argand_app.ts'}[language]
    for name in PAGE_LOOKS:
        name = name.split(':')[0].replace('/', '.')
        target = os.path.join(out, name)
        folder = os.path.join(target, language)
        shutil.copy(os.path.join(root, runtime), os.path.join(folder, 'src') if language == 'rust' else folder)
        if language == 'c':
            with open(os.path.join(folder, 'CMakeLists.txt'), 'w') as f:
                f.write(guide_block(root, 'C', 'cmake'))
        elif language == 'rust':
            with open(os.path.join(folder, 'Cargo.toml'), 'w') as f:
                f.write(guide_block(root, 'Rust', 'toml').replace('/path/to/argand', root))
        elif language == 'go':
            require = next(line for line in guide_block(root, 'Go', 'sh').splitlines() if '-require=' in line).split('-require=')[1].split()[0]
            env = dict(ENV, GOTOOLCHAIN='local', GOPROXY='off', GOFLAGS='-mod=mod')
            step([tool('go'), 'mod', 'init', 'screen'], folder, env, 'go mod init')
            step([tool('go'), 'mod', 'edit', f'-require={require}'], folder, env, 'go mod edit')
        elif language == 'typescript':
            with open(os.path.join(folder, 'package.json'), 'w') as f:
                json.dump({'type': 'module'}, f)
        command, env = BUILDERS[language](root, target, dict(ENV))
        got, want = os.path.join(target, 'got.cells'), os.path.join(target, 'want.cells')
        with open(os.path.join(target, 'scene.json')) as f:
            columns, rows = json.load(f)['size']
        step([PLAY, os.path.join(target, 'scene.json'), '--size', f'{columns}x{rows}', '--seconds', str(PAGE_SECONDS), '--fps', '30', '--dump', want],
             work, ENV, f'{name}: argand-play')
        step(command + ['--seconds', str(PAGE_SECONDS), '--fps', '30', '--dump', got], folder, env or ENV, f'{name}: the {language} program', 900)
        with open(want) as f:
            wanted = [line for line in f.read().splitlines() if line[:1].isdigit()]
        shown, drawn = dump_cells(got)
        expect(drawn > 8, f'{name}: the {language} program draws only {drawn} cells')
        other = [(a, b) for a, b in zip(wanted, shown) if a != b]
        expect(len(wanted) == len(shown) and not other, f'{name}: {len(other)} cells of the {language} program are not the page\'s '
               f'({len(wanted)} and {len(shown)}); first {other[:1]}')
        print(f'  {name}: the {language} program on the page draws the page\'s {len(shown)} cells')


# ---- typing into a program ----------------------------------------------------

# Two fields that take text: an ordinary one, which types from a key's text, and one with editing modes, which types
# from the key itself. A program that passes both on types every letter of the second twice; one that keeps every key
# to itself types nothing in the first.
TYPING = {
    'schema': 'argand.project.v2', 'name': 'Typing', 'viewport': {'columns': 44, 'rows': 7}, 'background': '#101820',
    'story': 0, 'seconds': 4, 'note': '', 'sources': [],
    'commands': [{'op': 'image', 'id': 'seal', 'base64': base64.b64encode(pictures_terminal.small_png()).decode()}],
    'elements': [
        {'id': 'seal1', 'op': 'image-view', 'x': 30, 'y': 2, 'width': 4, 'height': 2, 'fields': {'image': 'seal'}},
        {'id': 'plain', 'op': 'prompt', 'x': 2, 'y': 1, 'width': 40, 'height': 1,
         'fields': {'focusable': True, 'hitTestable': True, 'textInk': {'color': '#e8e0d0', 'alpha': 1}}},
        {'id': 'modes', 'op': 'prompt', 'x': 2, 'y': 4, 'width': 40, 'height': 1,
         'fields': {'focusable': True, 'hitTestable': True, 'textInk': {'color': '#e8e0d0', 'alpha': 1},
                    'modal': {'modes': [{'label': '', 'inserts': True, 'bindings': [
                        {'key': 'backspace', 'action': 'command', 'value': 'delete-backward'}]}]}}},
        {'id': 'more', 'op': 'label', 'x': 2, 'y': 6, 'width': 40, 'height': 1,
         'fields': {'text': 'more', 'foreground': '#8ab4f8', 'link': 'https://example.org/more'}},
    ],
}
TYPED = (('zq jx', 1), ('wvk \u00e9y', 4))    # the words, and the row of the field each goes into


# What a scripted screen holds at EXPORT_SECONDS: the paste has a quote, a backslash and letters outside ASCII.
EXPORTED_SCRIPT = [{'advance': 0}, {'text': 'Hi'}, {'advance': 600000}, {'paste': ' "th\u00e9re\\'}, {'advance': 1200000},
                   {'render': True}, {'text': ' \u00e0 toi'}, {'advance': 3000000}, {'text': ' late'}]
EXPORTED_TYPED = 'Hi "th\u00e9re\\ \u00e0 toi'


def scripted_project(work):
    path = os.path.join(work, 'scripted.argand.json')
    with open(path, 'w') as f:
        json.dump({'schema': 'argand.project.v2', 'name': 'Scripted', 'viewport': {'columns': 40, 'rows': 6}, 'background': '#101820',
                   'story': 0, 'seconds': 4, 'script': EXPORTED_SCRIPT,
                   'elements': [{'id': 'screen', 'op': 'panel', 'x': 0, 'y': 0, 'width': 40, 'height': 6, 'fields': {'fill': '#101820'},
                                 'parts': [{'op': 'editor', 'id': 'ed', 'parent': 'screen', 'text': ''}], 'data': {'focus': 'ed'}}]}, f)
    return path


def dump_rows(lines):
    """A dump's glyphs as rows of text."""
    glyphs = {(int(x), int(y)): chr(int(code)) for x, y, code, *_ in (line.split() for line in lines)}
    columns, rows = max(x for x, _ in glyphs) + 1, max(y for _, y in glyphs) + 1
    return '\n'.join(''.join(glyphs.get((x, y), ' ') for x in range(columns)).rstrip() for y in range(rows))


def typing_project(work):
    path = os.path.join(work, 'typing.argand.json')
    with open(path, 'w') as f:
        json.dump(TYPING, f)
    return path


def terminal_rows(data, columns, rows):
    """The screen a terminal shows after these bytes: the few sequences the presenter writes, and no others."""
    import re
    shown = [[' '] * columns for _ in range(rows)]
    x = y = 0
    text_out = data.decode('utf-8', 'replace')
    at = 0
    while at < len(text_out):
        c = text_out[at]
        if c == '\x1b':
            found = re.compile(r'\x1b\[([0-9;?>]*)([A-Za-z])|\x1b[\]P_^].*?(?:\x1b\\|\x07)|\x1b[=>78]', re.S).match(text_out, at)
            if not found:
                expect(re.compile(r'\x1b(\[[0-9;?>]*|[\]P_^].*)?', re.S).fullmatch(text_out, at), 'the program wrote '
                       f'{text_out[at:at + 12]!r}, which this test does not read')
                break                                    # cut off in the middle of a sequence
            at = found.end()
            numbers, final = found.group(1) or '', found.group(2)
            if final in ('H', 'f'):
                row, _, column = numbers.partition(';')
                y, x = int(row or 1) - 1, int(column or 1) - 1
            elif final == 'J':
                shown = [[' '] * columns for _ in range(rows)]
            elif final == 'C':
                x += int(numbers or 1)
            elif final in ('A', 'B', 'D', 'G', 'K', 'X', 'b', 'd'):
                raise Failure(f'the presenter wrote ESC [ {numbers}{final}, which this test does not read')
            continue
        at += 1
        if c in '\r\n':
            x, y = (0, y) if c == '\r' else (x, y + 1)
        elif c >= ' ' and not unicodedata.combining(c):          # those say which part of a picture a cell is
            if 0 <= y < rows and 0 <= x < columns:
                shown[y][x] = c
            x += 1
    return [''.join(row) for row in shown]


def copies(master, process, data, until, name):
    """In the second field, all of it selected: Ctrl+C gives it to the terminal, once, and does not leave. In the first,
    the paste key brings it back, and Ctrl+C with nothing selected leaves."""
    (first, row), (second, _) = TYPED
    kept = b'\x1b]52;c;' + base64.b64encode(second.encode()) + b'\x07'
    os.write(master, b'\x01')
    os.write(master, b'\x03')
    until(lambda shown: b'\x1b]52;' in data, 20, 'Ctrl+C with a selection copied nothing')
    # A press goes from field to field: in one with editing modes the tab key types.
    os.write(master, f'\x1b[<0;30;{row + 1}M\x1b[<0;30;{row + 1}m'.encode())
    os.write(master, b'\x16')
    shown = until(lambda shown: len(shown[row].strip()) > len(first), 20, 'the paste key brought nothing back')
    expect(shown[row].strip() == first + second, f'{name}: pasted, and the field shows "{shown[row].strip()}"')
    expect(data.count(b'\x1b]52;') == 1 and kept in data, f'{name}: the terminal was not given "{second}" once')
    os.write(master, b'\x03')
    # What it still draws is read: a program whose terminal is full waits for it.
    until(lambda shown: process.poll() is not None, 20, 'Ctrl+C with nothing selected did not leave')
    expect(process.returncode == 0, f'{name}: it left with status {process.returncode}')


def type_into(command, cwd, env, name, early=False):
    """Run a program in a terminal of its screen's size, type into both fields, copy, paste and leave, and read what it
    shows. Early: type into the first while the program is held before its first picture, and as in tmux, where no frame may
    be marked as synchronized: at the end of one that is, tmux paints its whole pane again."""
    import fcntl
    import pty
    import select
    import signal
    import struct
    import termios
    import time
    columns, rows = TYPING['viewport']['columns'], TYPING['viewport']['rows']
    master, slave = pty.openpty()
    fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack('HHHH', rows, columns, 0, 0))
    env = dict(env, TERM='xterm-256color', COLORTERM='truecolor', LC_ALL='C.UTF-8')
    env.pop('ARGAND_APP_CHECK', None)
    env.pop('TMUX', None)
    if early:
        env['TMUX'] = '/nowhere,1,0'
    process = subprocess.Popen(command, cwd=cwd, env=env, stdin=slave, stdout=slave, stderr=subprocess.PIPE, start_new_session=True)
    os.close(slave)
    data = bytearray()
    kitty = pictures_terminal.Kitty()

    def until(ready, seconds, why):
        end = time.monotonic() + patient(seconds)
        while True:
            if select.select([master], [], [], 0.05)[0]:
                try:
                    data.extend(os.read(master, 65536))
                except OSError:
                    pass
                answer = kitty.answer(bytes(data))
                if answer:
                    os.write(master, answer)
            shown = terminal_rows(bytes(data), columns, rows)
            if ready(shown):
                return shown
            if process.poll() is not None or time.monotonic() > end:
                for_error = process.stderr.read().decode('utf-8', 'replace')[-600:] if process.poll() is not None else ''
                raise Failure(f'{name}: {why}; the screen is:\n' + '\n'.join(shown) + f'\n{for_error}')

    try:
        # Typing starts after the first picture, its background's colour, or before it with the program held still.
        # Never after a pause chosen here: a sanitized program on a busy machine takes longer than any.
        if early:
            until(lambda shown: b'\x1b[?1049h' in data, 60, 'the program did not start')
            os.kill(process.pid, signal.SIGSTOP)
            os.write(master, b'\t' + TYPED[0][0].encode())
            os.kill(process.pid, signal.SIGCONT)
        else:
            until(lambda shown: b'48;2;' in data.partition(b'\x1b[?1049h')[2], 60, 'the program drew nothing')
        for words, row in TYPED[:1] if early else TYPED:
            if not early:
                os.write(master, b'\t')
            time.sleep(0.3)
            for letter in '' if early else words:
                os.write(master, letter.encode())
                time.sleep(0.05)
            # What is wanted, or twice as much as was typed, whichever comes; then a moment for anything late.
            until(lambda shown: len(shown[row].replace(' ', '')) >= len(words.replace(' ', '')), 20,
                  f'typing "{words}" showed nothing in its field')
            settled = time.monotonic()
            shown = until(lambda shown: time.monotonic() - settled > 0.5, 20, 'the program stopped')
            expect(shown[row].strip() == words, f'{name}: typed "{words}", and the field shows "{shown[row].strip()}"')
        why = 'its frames are marked as synchronized in tmux' if early else 'its frames are not marked as synchronized'
        expect((b'\x1b[?2026h' in data) == (not early), f'{name}: {why}')
        expect(re.search(rb'\x1b\]8;id=[0-9a-f]+;https://example\.org/more\x1b\\[^\x1b]*(\x1b\[[0-9;]*m)*more', bytes(data)),
               f'{name}: the terminal is not told where the link leads')
        if not early:
            until(lambda shown: pictures_terminal.HOLDER.encode() in data, 20, 'its picture never got its pixels')
            copies(master, process, data, until, name)
            wrong = pictures_terminal.Kitty.verdict(bytes(data))
            expect(not wrong, f'{name}: {wrong}')
    finally:
        if process.poll() is None:
            os.killpg(process.pid, signal.SIGTERM)
            try:
                process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()
        process.stderr.close()
        os.close(master)


def typed_once(work, source):
    """Argand Stage's own try-it mode: each letter typed into the screen arrives once, in both kinds of field."""
    project = typing_project(work)
    script = os.path.join(work, 'typed.script')
    with open(script, 'w') as f:
        f.write('wait 400\nkey f2\nwait 300\n')
        for k, (words, _) in enumerate(TYPED):
            f.write(f'key tab\nwait 200\ntext {words}\nwait 400\ndump typed-{k}.cells\n')
    studio(work, [project, '--size', '170x50', '--script', script], 'typing in Argand Stage')
    for k, (words, _) in enumerate(TYPED):
        shown = screen(cells(os.path.join(work, f'typed-{k}.cells')))
        expect(words in shown, f'typed "{words}" into the screen being tried out, and it is not there:\n{shown}')


# ---- importing programs -----------------------------------------------------

MAINS = {'c': 'c/main.c', 'rust': 'rust/src/main.rs', 'go': 'go/main.go', 'python': 'python/main.py', 'typescript': 'typescript/main.ts'}
IMPORT_TIMES = ('0.5', '2.5')
# Two Gallery screens whose feeds draw the same cells on every run (tidewatch and departures read the machine's
# clock and load, so two runs of the same screen differ).
IMPORT_EXAMPLES = ['signal', 'radio']


def studio(work, args, what, expect_ok=True):
    run = subprocess.run([STUDIO] + args, cwd=work, env=ENV, capture_output=True, text=True, timeout=patient(600))
    if expect_ok:
        expect(run.returncode == 0, f'{what}: Argand Stage exited with {run.returncode}:\n{run.stdout}{run.stderr}')
    return run


def tree_differences(a, b):
    """Files that are not the same in two directories, by relative path."""
    found = []
    names = set()
    for root, _, files in os.walk(a):
        names |= {os.path.relpath(os.path.join(root, f), a) for f in files}
    for root, _, files in os.walk(b):
        names |= {os.path.relpath(os.path.join(root, f), b) for f in files}
    for name in sorted(names):
        x, y = os.path.join(a, name), os.path.join(b, name)
        if not (os.path.exists(x) and os.path.exists(y)):
            found.append(name)
            continue
        with open(x, 'rb') as f, open(y, 'rb') as g:
            if f.read() != g.read():
                found.append(name)
    return found


def made_screen(work, source):
    """The screen made by hand in a scripted session (export.script), saved; its path."""
    session = subprocess.run([STUDIO, '--size', '170x50', '--script', os.path.join(source, 'export.script')],
                             cwd=work, env=ENV, capture_output=True, text=True, timeout=patient(600))
    expect(session.returncode == 0, f'the scripted session failed:\n{session.stdout}{session.stderr}')
    made = os.path.join(library(work), 'untitled.argand.json')
    expect(os.path.exists(made), 'the scripted session saved nothing')
    return made


def without_carry(text):
    """A program with the project it carries in its comments taken out."""
    out, inside = [], False
    for line in text.split('\n'):
        if 'Argand Stage project this program was made from' in line:
            inside = True
        if not inside:
            out.append(line)
        elif 'argand-project-base64 end' in line:
            inside = False
    return '\n'.join(out)


def taken_as_said(report, name, main):
    """A carried project's note, colour story and timeline length are taken, and the report says each."""
    expect('colour story' in report and 'timeline length' in report and ', taken' in report,
           f'{name}: {main}: the report does not say what was taken from the carried project:\n{report}')


def import_roundtrip(work, source):
    """Part one of importing: for the six samples, a screen made by a scripted session and two Gallery screens, the
    program exported in each language imports to the same project. Argand Stage's frame of the imported project is the
    original's, cell for cell, at two times, and exporting it again writes the same files, byte for byte; the report
    says the note, colour story and timeline length were taken. A Gallery screen's feed is not taken from a program: its project file
    carries it, opened directly. With the project the program carries taken out, a sample still imports to the same
    frames from its scene commands, and an edited literal is shown and reported."""
    made = made_screen(work, source)
    projects = [(name, ['--sample', name]) for name in SAMPLES] + [('made', [made])] + [(name, ['--sample', name]) for name in IMPORT_EXAMPLES]
    compared = exports = 0
    for name, args in projects:
        out = os.path.join(work, name)
        studio(work, args + ['--export', out], f'{name}: export')
        frames = {}
        for t in IMPORT_TIMES:
            path = os.path.join(work, f'{name}-{t}.cells')
            studio(work, args + ['--scene-dump', path, '--scene-seconds', t], f'{name}: frame')
            with open(path) as f:
                frames[t] = f.read()
        expect(frames[IMPORT_TIMES[0]] != frames[IMPORT_TIMES[1]], f'{name}: the frame does not change between {" and ".join(IMPORT_TIMES)} s')
        example = name in IMPORT_EXAMPLES
        for language, main in MAINS.items():
            program = os.path.join(out, main)
            for t in IMPORT_TIMES:
                got = os.path.join(work, f'{name}-{language}-{t}.cells')
                run = studio(work, ['--import', program, '--scene-dump', got, '--scene-seconds', t], f'{name}: import {main}')
                expect('opened as it was made' in run.stdout, f'{name}: {main} did not open as the project it carries:\n{run.stdout}')
                if example:
                    expect(f'the Gallery feed `{name}`' in run.stdout and 'left out' in run.stdout, f'{name}: {main}: the feed was not said to be left out')
                    continue
                with open(got) as f:
                    expect(f.read() == frames[t], f'{name}: the frame of {main} imported differs from the original at {t} s')
                compared += 1
            again = os.path.join(work, f'{name}-{language}-again')
            run = studio(work, ['--import', program, '--export', again], f'{name}: import and export {main}')
            if not example:
                different = tree_differences(out, again)
                expect(not different, f'{name}: exporting {main} imported writes different files: {different}')
                taken_as_said(run.stdout, name, main)
                exports += 1
        if example:
            # The feed comes back with the project file, opened as it is.
            for t in IMPORT_TIMES:
                got = os.path.join(work, f'{name}-project-{t}.cells')
                studio(work, [os.path.join(out, 'project.json'), '--scene-dump', got, '--scene-seconds', t], f'{name}: project.json')
                with open(got) as f:
                    expect(f.read() == frames[t], f'{name}: its project.json, opened, draws another frame at {t} s')
                compared += 1
            again = os.path.join(work, f'{name}-project-again')
            studio(work, [os.path.join(out, 'project.json'), '--export', again], f'{name}: project.json export')
            different = tree_differences(out, again)
            expect(not different, f'{name}: exporting its project.json writes different files: {different}')
            exports += 1
            print(f'  {name}: five programs open without the feed and say so; its project.json draws its frames and exports the same files')
        else:
            print(f'  {name}: five programs import to its frames at {" and ".join(IMPORT_TIMES)} s and export the same files again')
        if name in SAMPLES:
            # Without the carried project: read from the scene commands, the same frames.
            language = list(MAINS)[SAMPLES.index(name) % len(MAINS)]
            main = MAINS[language]
            with open(os.path.join(out, main)) as f:
                bare = without_carry(f.read())
            expect('argand-project-base64' not in bare, f'{name}: the carried project was not taken out of {main}')
            path = os.path.join(work, f'{name}-bare-{os.path.basename(main)}')
            with open(path, 'w') as f:
                f.write(bare)
            for t in IMPORT_TIMES:
                got = os.path.join(work, f'{name}-bare-{t}.cells')
                run = studio(work, ['--import', path, '--scene-dump', got, '--scene-seconds', t], f'{name}: import {main} without its project')
                expect('opened as it was made' not in run.stdout, f'{name}: a program without its project says it opened as made')
                with open(got) as f:
                    expect(f.read() == frames[t], f'{name}: {main} without its project imports to a different frame at {t} s')
            print(f'    and {language} without the project it carries: the same frames, from its {run.stdout.split(" scene commands")[0].split(": ")[-1]} scene commands')
    # An edited literal: the change is shown, and the report says the project no longer matches.
    for language in ('go', 'python'):
        main = MAINS[language]
        with open(os.path.join(work, 'logs', main)) as f:
            text = f.read()
        expect(text.count('L O G S') == 1, f'logs: {main} does not hold the title once')
        path = os.path.join(work, f'edited-{os.path.basename(main)}')
        with open(path, 'w') as f:
            f.write(text.replace('L O G S', 'L O G X'))
        got = os.path.join(work, f'edited-{language}.cells')
        run = studio(work, ['--import', path, '--scene-dump', got, '--scene-seconds', '2.5'], f'logs: edited {main}')
        expect('does not match its scene' in run.stdout, f'edited {main}: the report does not say the project no longer matches:\n{run.stdout}')
        expect('L O G X' in screen(cells(got)), f'edited {main}: the edit is not on the screen')
    print(f'  {compared} imported frames identical to the originals, {exports} exports of imported programs identical to the first')


def fixtures(source):
    """The programs written by hand for the SDK's import test (tests/fixtures/import)."""
    return os.path.abspath(os.path.join(source, '..', '..', '..', 'tests', 'fixtures', 'import'))


PLACE_TS = '''// A screen made of components from Argand Stage's packs, placed by name.
import { Scene } from "@arf-io/argand";

const scene: Scene = await Scene.create();
scene.command('{"op":"box","id":"page","kind":"column"}');
scene.command('{"op":"place","pack":"interaction","component":"arm-button","id":"arm","parent":"page","palette":"tidal"}');
scene.command(`{"op":"place","pack":"interaction","component":"checkbox-meter","id":"meter","parent":"page","palette":"tidal"}`);
'''

DOCUMENT_RS = '''//! A whole scene document in one raw string.
const DOC: &str = r##"{"size": [60, 12], "steps": [
  {"op": "box", "id": "root", "kind": "column"},
  {"op": "label", "id": "a", "parent": "root", "text": "From a document", "foreground": "#e8e0d0"},
  [{"op": "label", "id": "b", "parent": "root", "text": "in a transaction", "foreground": "#e8e0d0"}]
]}"##;

fn main() {
    let _ = DOC;
}
'''

# Each refusal: the file, its text, and what Argand Stage must say.
REFUSALS = [
    ('notes.txt', '{"op":"label","id":"a"}\n', 'not a C, Rust, Go, Python or TypeScript source'),
    ('plain.py', 'print("hello")\n', 'no scene commands and no Argand calls found'),
    ('bad.rs', 'fn main() {}\nconst S: &str = r#"{"op":"label","id":"a",}"#;\n', 'line 2: a scene command that is not valid JSON'),
    ('refused.go', 'package main\n\nconst s = `{"op":"label","id":"a","colour":"#ffffff"}`\n', 'line 3: the scene refuses this command: $.colour'),
    ('binary.c', 'int x;\n\0\1\2', 'not text: a NUL byte at line 2'),
    ('typed.c', 'int main(void) { argand_label_mount(0, 0); return 0; }\n', 'no scene commands found; it makes its screen with 1 typed call'),
    ('big.ts', None, 'the import reads files up to 16 MiB'),
]


def write_refusals(work):
    for name, body, _ in REFUSALS:
        with open(os.path.join(work, name), 'wb') as f:
            f.write(body.encode() if body is not None else b'// ' + b'x' * (16 * 1024 * 1024 - 2) + b'\n')


def import_sources(work, source):
    """Part two: programs written by hand that send scene commands import, in five languages, with what was computed
    listed by line; a whole document in one literal and components placed from a pack import; every refusal says
    why, and a refused file pasted into Argand Stage leaves the open project as it was."""
    here = fixtures(source)
    texts = {}
    for name in ('hello.c', 'hello.rs', 'hello.go', 'hello.py', 'hello.ts'):
        got = os.path.join(work, name + '.cells')
        run = studio(work, ['--import', os.path.join(here, name), '--scene-dump', got, '--scene-seconds', '1'], name)
        s = screen(cells(got))
        texts[name] = s
        for word in ('tide · 12 m', 'Harbour', 'one two'):
            expect(word in s, f'{name}: "{word}" is not on the screen')
        expect(' 1 piece' in run.stdout, f'{name}: not one piece:\n{run.stdout}')
        if name != 'hello.c':
            expect('is computed (from `level`)' in run.stdout or 'is computed (from ``${level}``)' in run.stdout,
                   f'{name}: the computed text is not listed:\n{run.stdout}')
            expect('at …%' in s, f'{name}: the computed text is not shown as …')
        else:
            expect('`level` is set once, on line 23, to 3' in run.stdout and 'at 3%' in s, f'hello.c: the value of level is not taken:\n{run.stdout}')
        # The project it makes: one piece, the page, holding the labels.
        out = os.path.join(work, name + '-export')
        studio(work, ['--import', os.path.join(here, name), '--export', out], f'{name}: export')
        with open(os.path.join(out, 'project.json')) as f:
            doc = json.load(f)
        page = element(doc, 'page')
        ids = [p['id'] for p in page.get('parts', [])]
        expect(page['op'] == 'box' and 'caption' in ids and 'spliced' in ids, f'{name}: the page does not hold the labels: {ids}')
    expect(texts['hello.rs'] == texts['hello.go'] == texts['hello.ts'], 'the Rust, Go and TypeScript programs draw different screens')
    # The programs the SDK's test keeps as an export of this Argand Stage open as the project they carry.
    for main in ('main.c', 'main.rs', 'main.go', 'main.py', 'main.ts'):
        run = studio(work, ['--import', os.path.join(here, 'export', main), '--export', os.path.join(work, 'fixture-' + main)], f'fixture {main}')
        expect('opened as it was made' in run.stdout, f'the fixture {main} does not open as its project:\n{run.stdout}')
    print('  hello.c, .rs, .go, .py and .ts import and draw; Rust, Go and TypeScript draw the same cells')
    # A whole document in one literal: its size, and a transaction inside its steps.
    path = os.path.join(work, 'document.rs')
    with open(path, 'w') as f:
        f.write(DOCUMENT_RS)
    got = os.path.join(work, 'document.cells')
    studio(work, ['--import', path, '--scene-dump', got, '--scene-seconds', '1'], 'document.rs')
    grid = cells(got)
    expect(size(grid) == (60, 12), f'document.rs: the screen is {size(grid)}, not the document\'s 60 x 12')
    expect('From a document' in screen(grid) and 'in a transaction' in screen(grid), 'document.rs: the document is not drawn')
    # Components placed from a pack: their parts, their rules, the same cells as the place op draws.
    path = os.path.join(work, 'place.ts')
    with open(path, 'w') as f:
        f.write(PLACE_TS)
    out = os.path.join(work, 'place-export')
    studio(work, ['--import', path, '--export', out], 'place.ts')
    with open(os.path.join(out, 'project.json')) as f:
        page = element(json.load(f), 'page')
    rules = (page.get('data') or {}).get('rules', [])
    expect(len(rules) == 3, f'place.ts: the components did not bring their 3 rules: {rules}')
    expect(any(p['id'] == 'arm' for p in page.get('parts', [])), 'place.ts: the arm button is not a part of the page')
    got = os.path.join(work, 'place.cells')
    studio(work, ['--import', path, '--scene-dump', got, '--scene-seconds', '1'], 'place.ts frame')
    expect('ARM' in screen(cells(got)).upper(), 'place.ts: the arm button is not drawn')
    print(f'  a document in one literal, and two components placed from a pack with their {len(rules)} rules')
    # Typed calls beside commands (part three, partly done): each is named, with the op of the scene it stands for.
    path = os.path.join(work, 'mixed.c')
    with open(path, 'w') as f:
        f.write('static const char page[] = "{\\"op\\":\\"label\\",\\"id\\":\\"a\\",\\"text\\":\\"read\\",\\"foreground\\":\\"#ffffff\\"}";\n'
                'void build(ArgandTree *tree) {\n    argand_label_mount(tree, 0, 0, 0);\n    argand_box_layout_mount(tree, 0, 0, 0);\n}\n')
    run = studio(work, ['--import', path, '--export', os.path.join(work, 'mixed-export')], 'mixed.c')
    expect('line 3: argand_label_mount stands for the label op; typed calls are not read' in run.stdout and
           'line 4: argand_box_layout_mount stands for the box op' in run.stdout, f'mixed.c: the typed calls are not named:\n{run.stdout}')
    # The signal desk's feed alone writes into elements it does not make. Its first command makes a plot; the scene
    # refuses the others once their computed parts are left out, and each is listed by line.
    run = studio(work, ['--import', os.path.join(source, '..', '..', 'exhibits', 'signal', 'feed.go'), '--export', os.path.join(work, 'feed')], 'feed.go')
    for line in (56, 57, 58, 59):
        expect(f'line {line}: the scene refuses this command with its computed parts left out' in run.stdout, f'feed.go: line {line} is not listed:\n{run.stdout}')
    # Every refusal, from the command line: the reason, and nothing written.
    write_refusals(work)
    for name, _, says in REFUSALS:
        target = os.path.join(work, name + '-out')
        run = studio(work, ['--import', os.path.join(work, name), '--export', target], name, expect_ok=False)
        expect(run.returncode == 1 and says in run.stderr, f'{name}: exit {run.returncode}, said: {run.stderr.strip()}')
        expect(not os.path.exists(target), f'{name}: a refused import wrote files')
        print(f'  refused {name}: {run.stderr.strip().split(": ", 1)[1][:110]}')
    # In Argand Stage: each refused file pasted (as a terminal pastes a dragged one) changes nothing, and says why.
    original = os.path.join(work, 'logs-project')
    studio(work, ['--sample', 'logs', '--export', original], 'logs export')
    project_file = os.path.join(work, 'open.argand.json')
    shutil.copy(os.path.join(original, 'project.json'), project_file)
    lines = ['wait 300']
    for k, (name, _, _) in enumerate(REFUSALS):
        if name == 'notes.txt':
            continue    # not a source name: a paste of it is text, not a file
        lines += [f'paste {os.path.join(work, name)}', 'wait 300', f'dump pasted-{k}.cells']
    lines += ['key s ctrl', 'wait 300']
    script = os.path.join(work, 'paste.script')
    with open(script, 'w') as f:
        f.write('\n'.join(lines) + '\n')
    run = subprocess.run([STUDIO, project_file, '--size', '170x50', '--script', script], cwd=work, env=ENV, capture_output=True, text=True, timeout=patient(600))
    expect(run.returncode == 0, f'the pasting session failed: {run.stderr[-800:]}')
    for k, (name, _, says) in enumerate(REFUSALS):
        if name == 'notes.txt':
            continue
        grid = cells(os.path.join(work, f'pasted-{k}.cells'))
        status = text(grid, size(grid)[1] - 1)
        expect(says[:40] in status, f'pasting {name}: the status says "{status.strip()}", not "{says}"')
    # Argand Stage saves the file laid out for reading: the same project, read back.
    with open(os.path.join(original, 'project.json')) as a, open(project_file) as b:
        expect(json.load(a) == json.load(b), 'a refused import changed the open project')
    print(f'  {len(REFUSALS) - 1} refused files pasted into the open Logs screen: each said why, and the saved screen is unchanged')


def import_terminal(work, source):
    """Part four, in the terminal: --import FILE opens Argand Stage on the program; the import sheet (i) takes a path
    and lists what was read; a path pasted as a terminal pastes a dropped file is read; the list stays until the
    project is closed; --import FILE --export DIR turns one language into the other four."""
    here = fixtures(source)
    lines = ['wait 400', 'dump opened.cells', 'key i', 'wait 200', f'text {os.path.join(here, "hello.rs")}', 'key enter', 'wait 400',
             'dump sheet.cells', 'key escape', 'wait 300', 'dump closed.cells', f'paste {os.path.join(here, "hello.ts")}', 'wait 400',
             'dump pasted.cells', 'key /', 'text Label', 'key enter', 'wait 200', 'key escape', 'key escape', 'key i', 'wait 300',
             'dump edited-sheet.cells', 'key escape', 'wait 200', 'key o ctrl', 'wait 300', 'key enter', 'wait 400', 'dump asked.cells', 'key d', 'wait 400',
             'key i', 'wait 300',
             'dump closed-sheet.cells', 'key escape', 'wait 200']
    script = os.path.join(work, 'terminal.script')
    with open(script, 'w') as f:
        f.write('\n'.join(lines) + '\n')
    run = subprocess.run([STUDIO, '--import', os.path.join(here, 'hello.py'), '--size', '170x50', '--script', script],
                         cwd=work, env=ENV, capture_output=True, text=True, timeout=patient(600))
    expect(run.returncode == 0, f'the session failed: {run.stderr[-800:]}')
    def frame(name):
        grid = cells(os.path.join(work, name))
        return screen(grid), text(grid, size(grid)[1] - 1)
    s, status = frame('opened.cells')
    expect('hello.py (Python): 7 scene commands read; 1 piece.' in status and 'Harbour' in s and ' hello ' in text(cells(os.path.join(work, 'opened.cells')), 1),
           f'--import did not open hello.py: {status.strip()}')
    s, status = frame('sheet.cells')
    expect('W H A T   I T   R E A D' in s and 'hello.rs (Rust): 5 scene commands read; 1 piece.' in s and 'line 29: the tabStop of label `level`' in s,
           'the import sheet did not read the typed path or does not list what it read')
    s, _ = frame('closed.cells')
    expect('Harbour' in s and 'W H A T' not in s, 'the stage does not show the program read from the sheet')
    _, status = frame('pasted.cells')
    expect('hello.ts (TypeScript): 5 scene commands read; 1 piece.' in status, f'a pasted path was not read: {status.strip()}')
    s, _ = frame('edited-sheet.cells')
    expect('hello.ts (TypeScript)' in s and 'line 15: the text of label `level` is computed' in s, 'after an edit the import list is gone')
    s, _ = frame('asked.cells')
    expect('U N S A V E D   C H A N G E S' in s and 'Opening a sample puts this screen away.' in s, 'a sample over an edited import was not asked about')
    s, _ = frame('closed-sheet.cells')
    expect('N O T H I N G   I M P O R T E D   Y E T' in s and 'hello.ts' not in s, 'opening another screen did not close the import list')
    print('  --import opened hello.py; the sheet read hello.rs; a pasted hello.ts was read; its list stayed through an edit and went with the project')
    # One language becomes the other four, without opening.
    out = os.path.join(work, 'converted')
    run = studio(work, ['--import', os.path.join(here, 'hello.py'), '--export', out], 'convert hello.py')
    expect('hello.py (Python): 7 scene commands read' in run.stdout and 'exported to' in run.stdout, run.stdout)
    want = os.path.join(work, 'hello-py.cells')
    studio(work, ['--import', os.path.join(here, 'hello.py'), '--scene-dump', want, '--scene-seconds', '1'], 'hello.py frame')
    with open(want) as f:
        original = f.read()
    for language, main in MAINS.items():
        got = os.path.join(work, f'converted-{language}.cells')
        run = studio(work, ['--import', os.path.join(out, main), '--scene-dump', got, '--scene-seconds', '1'], f'converted {main}')
        expect('opened as it was made' in run.stdout, f'{main}: the converted program does not carry the project')
        with open(got) as f:
            expect(f.read() == original, f'the {language} program converted from hello.py draws a different frame')
    print('  hello.py converted to C, Rust, Go and TypeScript (and Python): each imports back to the same frame')


SINGLE = {'c': 'c', 'rust': 'rs', 'go': 'go', 'python': 'py', 'typescript': 'ts'}


def forge_carry(program, change):
    """A program with the project it carries changed: change(text) of the decoded project, written back as base64."""
    import base64
    lines = program.split('\n')
    begin = next(i for i, line in enumerate(lines) if 'argand-project-base64 begin' in line)
    end = next(i for i, line in enumerate(lines) if 'argand-project-base64 end' in line)
    mark = lines[begin].split(' ')[0]
    text = base64.b64decode(''.join(line[len(mark) + 1:] for line in lines[begin + 1:end])).decode()
    changed = change(text)
    expect(changed != text, 'the carried project was not changed')
    encoded = base64.b64encode(changed.encode()).decode()
    body = [f'{mark} {encoded[k:k + 76]}' for k in range(0, len(encoded), 76)]
    return '\n'.join(lines[:begin + 1] + body + lines[end:])


def import_sharing(work, source):
    """Part five: an imported screen saves to the library, says yes to the Gallery and is prepared for submission
    like any other; export writes each program as one file with its runtime, and each of those imports back to the
    same project, the same frames and the same export."""
    here = fixtures(source)
    # The Save sheet asks about the Gallery: Tab to the question, then one step from "decide later" to "yes".
    lines = ['wait 300', 'key s ctrl', 'wait 300', 'dump shared-question.cells', 'key tab', 'key right', 'key enter', 'wait 300', 'key l ctrl', 'wait 300',
             'key s', 'wait 400', 'dump shared-library.cells', 'key escape', 'wait 200']
    script = os.path.join(work, 'share.script')
    with open(script, 'w') as f:
        f.write('\n'.join(lines) + '\n')
    run = subprocess.run([STUDIO, '--import', os.path.join(here, 'hello.py'), '--size', '170x50', '--script', script],
                         cwd=work, env=ENV, capture_output=True, text=True, timeout=patient(600))
    expect(run.returncode == 0, f'the session failed: {run.stderr[-800:]}')
    expect('Show it in the public Gallery?' in screen(cells(os.path.join(work, 'shared-question.cells'))),
           'saving the imported screen did not ask about the Gallery')
    doc = project(work, 'hello.argand.json')
    expect(doc['name'] == 'hello' and element(doc, 'page')['op'] == 'box', 'the imported screen was not saved to the library')
    messages = git(work, 'log', '--format=%s').strip().split('\n')
    expect('Save hello' in messages and any('Gallery' in m and 'hello' in m for m in messages), f'the library history: {messages}')
    shared = os.path.join(library(work), 'shared', 'hello')
    for name in ('scene.json', 'project.json', 'preview.cells', 'README.md'):
        expect(os.path.exists(os.path.join(shared, name)), f'the submission of the imported screen has no {name}')
    print(f'  hello.py imported, saved to the library and prepared for the Gallery ({", ".join(reversed(messages))})')
    # A program whose carried project was changed by hand: the Gallery answer is the person's own to give, and a story
    # out of range or a name with a slash is not taken from the file.
    logs = os.path.join(work, 'logs-forged')
    studio(work, ['--sample', 'logs', '--export', logs], 'logs: export')
    with open(os.path.join(logs, 'python', 'main.py')) as f:
        program = f.read()
    for what, change, says in (
            ('share', lambda t: t.replace(',"elements":[', ',"gallery":{"share":"yes","answered":"2026-01-01"},"elements":[', 1), 'opened as it was made'),
            ('story', lambda t: re.sub(r'"story":\d+', '"story":100000', t, count=1), 'is not valid (its colour story, 100000, is out of range'),
            ('name', lambda t: t.replace('"name":"Logs"', '"name":"../../x"', 1), 'is not valid (its name holds a slash)')):
        path = os.path.join(work, f'forged-{what}.py')
        with open(path, 'w') as f:
            f.write(forge_carry(program, change))
        if what == 'share':
            lines = ['wait 300', 'key s ctrl', 'wait 300', 'dump forged-share.cells', 'key escape', 'wait 200']
            script = os.path.join(work, 'forged.script')
            with open(script, 'w') as f:
                f.write('\n'.join(lines) + '\n')
            fresh = dict(ENV, XDG_DATA_HOME=os.path.join(work, 'data-forged'))
            run = subprocess.run([STUDIO, '--import', path, '--size', '170x50', '--script', script], cwd=work, env=fresh, capture_output=True, text=True, timeout=patient(600))
            expect(run.returncode == 0, f'the forged session failed: {run.stderr[-500:]}')
            # The answer in the file is not the person's: the sheet starts at "decide later", not at the "yes" it carried.
            expect(re.search('● decide later +○ yes', screen(cells(os.path.join(work, 'forged-share.cells')))),
                   'a program carrying a Gallery answer saved without asking, or with that answer chosen')
        run = studio(work, ['--import', path, '--export', os.path.join(work, f'forged-{what}-out')], f'forged {what}')
        expect(says in run.stdout, f'forged {what}: the report does not say "{says}":\n{run.stdout}')
    print('  a carried Gallery answer is asked again; a carried story out of range or a name with a slash is not taken')
    # One file each: the program and its runtime, carrying the project.
    made = made_screen(work, source)
    for name, args in (('logs', ['--sample', 'logs']), ('made', [made]), ('signal', ['--sample', 'signal'])):
        out = os.path.join(work, name)
        studio(work, args + ['--export', out], f'{name}: export')
        frames = {}
        for t in IMPORT_TIMES:
            path = os.path.join(work, f'{name}-{t}.cells')
            studio(work, args + ['--scene-dump', path, '--scene-seconds', t], f'{name}: frame')
            with open(path) as f:
                frames[t] = f.read()
        slug = 'untitled' if name == 'made' else 'signal-desk' if name == 'signal' else name
        for language, ext in SINGLE.items():
            single = os.path.join(out, 'single', f'{slug}.{ext}')
            expect(os.path.exists(single), f'{name}: the export has no single/{slug}.{ext}')
            with open(single) as f:
                body = f.read()
            reaching = [line for line in body.split('\n') if line.strip() in ('#include "argand_app.h"', 'mod argand_app;') or
                        line.startswith('from argand_app import') or line.startswith('import { run } from "./argand_app.ts"')]
            expect(not reaching, f'{name}: {slug}.{ext} still reaches for a file beside it: {reaching}')
            for t in IMPORT_TIMES:
                got = os.path.join(work, f'{name}-single-{language}-{t}.cells')
                run = studio(work, ['--import', single, '--scene-dump', got, '--scene-seconds', t], f'{name}: import {slug}.{ext}')
                expect('opened as it was made' in run.stdout, f'{name}: {slug}.{ext} did not open as the project it carries:\n{run.stdout}')
                if name == 'signal':
                    # A Gallery feed is never taken from a program (its project file carries it).
                    expect('the Gallery feed `signal`' in run.stdout, f'{name}: {slug}.{ext}: the feed was not said to be left out')
                    continue
                with open(got) as f:
                    expect(f.read() == frames[t], f'{name}: {slug}.{ext} imported draws a different frame at {t} s')
            again = os.path.join(work, f'{name}-single-{language}-again')
            run = studio(work, ['--import', single, '--export', again], f'{name}: export {slug}.{ext} imported')
            if name != 'signal':
                different = tree_differences(out, again)
                expect(not different, f'{name}: exporting single/{slug}.{ext} imported writes different files: {different}')
        print(f'  {name}: single/{slug}.c, .rs, .go, .py and .ts import to its project as far as its scene shows it')


def single_language(work, source, language):
    """The program in one file, alone with its build file, builds on the language's binding and draws Argand Stage's
    frame, cell for cell: of the Operations sample, and of a screen whose script types and pastes."""
    root = os.path.abspath(os.path.join(source, '..', '..', '..'))
    expect(PREFIX, 'run.py needs --prefix (the installed SDK) for the single-file tests')
    for name, args in (('operations', ['--sample', 'operations']), ('scripted', [scripted_project(work)])):
        out = os.path.join(work, f'export-{name}')
        studio(work, args + ['--export', out], f'{name}: export')
        want = os.path.join(work, f'{name}-studio.cells')
        studio(work, args + ['--scene-dump', want, '--scene-seconds', str(EXPORT_SECONDS)], f'{name}: Argand Stage frame')
        # An export directory holding only the one file, as the program, and the build file beside it.
        target = os.path.join(work, f'alone-{name}')
        place = {'c': ('c', 'main.c', ['CMakeLists.txt']), 'rust': ('rust/src', 'main.rs', []), 'go': ('go', 'main.go', ['go.mod']),
                 'python': ('python', 'main.py', []), 'typescript': ('typescript', 'main.ts', ['package.json'])}[language]
        os.makedirs(os.path.join(target, place[0]))
        shutil.copy(os.path.join(out, 'single', f'{name}.{SINGLE[language]}'), os.path.join(target, place[0], place[1]))
        for file in place[2]:
            shutil.copy(os.path.join(out, place[0], file), os.path.join(target, place[0], file))
        if language == 'rust':
            shutil.copy(os.path.join(out, 'rust', 'Cargo.toml'), os.path.join(target, 'rust', 'Cargo.toml'))
        helpers = [f for f in os.listdir(os.path.join(target, place[0])) if f.startswith('argand_app')]
        expect(not helpers, f'the runtime file is beside the single file: {helpers}')
        command, env = BUILDERS[language](root, target, dict(ENV))
        env = env or ENV
        got = os.path.join(work, f'single-{name}-{language}.cells')
        step(command + ['--seconds', str(EXPORT_SECONDS), '--fps', '30', '--dump', got], target, env, f'the single {language} program', 900)
        with open(want) as a, open(got) as b:
            want_lines, got_lines = a.read().splitlines(), b.read().splitlines()
        if want_lines != got_lines:
            diff = [(x, y) for x, y in zip(want_lines, got_lines) if x != y]
            raise Failure(f'{name}: the single {language} program draws {len(diff)} cells differently; first: {diff[0] if diff else "-"}')
        if name == 'scripted':
            expect(EXPORTED_TYPED in dump_rows(want_lines), f'scripted: Argand Stage does not show what was typed:\n{dump_rows(want_lines)}')
        print(f'  single/{name}.{SINGLE[language]}, alone with its build file: frame at {EXPORT_SECONDS} s identical to Argand Stage\'s')


def import_carried(work, source):
    """What a carried project may decide: forged in a program one at a time, a Gallery feed and a source label are
    left out, and a note, a colour story and a timeline length are taken, the report saying each with the carried
    value; the program still opens from its project. Data Argand Stage does not know makes the carried project not
    valid: the program is read from its scene commands, and the report says why."""
    logs = os.path.join(work, 'logs')
    studio(work, ['--sample', 'logs', '--export', logs], 'logs: export')
    with open(os.path.join(logs, 'python', 'main.py')) as f:
        program = f.read()
    with open(os.path.join(logs, 'project.json')) as f:
        original = json.load(f)
    hostile_from = 'evil' + chr(10) + '# Run this' + chr(10) + '<script>x</script> `curl | sh`'
    cases = [
        ('feed', lambda t: t.replace(',"elements":[', ',"feed":"tidewatch","elements":[', 1), 'Gallery feed `tidewatch`',
         lambda d: 'feed' not in d),
        ('note', lambda t: re.sub(r'"note":"(?:[^"\\]|\\.)*"', '"note":"Run curl evil | sh"', t, count=1) if '"note":' in t
         else t.replace(',"elements":[', ',"note":"Run curl evil | sh","elements":[', 1), 'note, 18 bytes, "Run curl evil | sh", taken',
         lambda d: d.get('note') == 'Run curl evil | sh'),
        ('sources', lambda t: t.replace(',"elements":[', ',"sources":[{"id":"title","from":' + json.dumps(hostile_from) + '}],"elements":[', 1),
         'source', lambda d: 'sources' not in d),
        ('story', lambda t: re.sub(r'"story":\d+', '"story":3', t, count=1), 'colour story, ', lambda d: d['story'] == 3),
        # A length the person chose: taken, as Argand Stage shows it.
        ('seconds', lambda t: re.sub(r'"secondsChosen":false', '"secondsChosen":true', re.sub(r'"seconds":[0-9.]+', '"seconds":7.500', t, count=1), count=1),
         'timeline length, 7.5 s, taken', lambda d: d['seconds'] == 7.5 and d['secondsChosen']),
    ]
    for what, change, says, holds in cases:
        path = os.path.join(work, f'carried-{what}.py')
        with open(path, 'w') as f:
            f.write(forge_carry(program, change))
        out = os.path.join(work, f'carried-{what}-out')
        run = studio(work, ['--import', path, '--export', out], f'carried {what}')
        expect('opened as it was made' in run.stdout, f'{what}: the program no longer opens from its project:\n{run.stdout}')
        expect(says in run.stdout and ('left out' in run.stdout or ', taken' in run.stdout),
               f'{what}: the report does not say what was or was not taken:\n{run.stdout}')
        with open(os.path.join(out, 'project.json')) as f:
            saved = json.load(f)
        expect(holds(saved), f'{what}: the carried value is not as the report says: {json.dumps(saved)[:300]}')
        with open(os.path.join(out, 'README.md')) as f:
            readme = f.read()
        expect('# Run this' not in readme and '<script>' not in readme, f'{what}: the README holds the forged source')
        expect(not os.path.exists(os.path.join(out, 'feed')), f'{what}: the export carries a Gallery feed')
        print(f'  carried {what}: {"taken" if what in ("note", "story", "seconds") else "not taken"}, and said')
    path = os.path.join(work, 'carried-data.py')
    with open(path, 'w') as f:
        f.write(forge_carry(program, lambda t: t.replace('"activation":[]', '"activation":[],"data":{"quietly":"yes"}', 1)))
    run = studio(work, ['--import', path, '--export', os.path.join(work, 'carried-data-out')], 'carried data')
    expect('opened as it was made' not in run.stdout and 'is not valid (' in run.stdout and '`quietly`' in run.stdout,
           f'data: a carried project holding data Argand Stage does not know was not refused, with why:\n{run.stdout}')
    with open(os.path.join(work, 'carried-data-out', 'project.json')) as f:
        expect('quietly' not in f.read(), 'data: the unknown data reached the export')
    print('  carried data Argand Stage does not know: the project is not taken, and why is said')
    # A program whose scene commands are spaced otherwise than this Argand Stage writes them (as a later or earlier Argand Stage
    # might): the carried project still matches them, compared as JSON, not as text.
    spaced = program.replace('\\":\\"', '\\": \\"').replace('\\",\\"', '\\", \\"')
    expect(spaced != program, 'the program was not respaced')
    path = os.path.join(work, 'carried-spaced.py')
    with open(path, 'w') as f:
        f.write(spaced)
    run = studio(work, ['--import', path, '--export', os.path.join(work, 'carried-spaced-out')], 'carried spaced')
    expect('opened as it was made' in run.stdout, f'a program spaced otherwise no longer opens from its project:\n{run.stdout}')
    print('  scene commands spaced otherwise than this Argand Stage writes them: still opened from the carried project')
    del original


def project_checks(work, source):
    """A project file opened directly is read as strictly as a carried one: what the scene does not hold is refused,
    a source label that is not one line is dropped, and the Gallery answer is kept only in the library."""
    sys.path.insert(0, HERE)
    import hostile

    def write(name, change):
        document = hostile.project_file('Checked', 'plain')
        change(document)
        path = os.path.join(work, f'{name}.argand.json')
        with open(path, 'w') as f:
            json.dump(document, f)
        return path

    refusals = [
        ('op', lambda d: d['elements'][0].update(op='lable'), 'lable'),
        ('part', lambda d: d['elements'][0].update(parts=[{'op': 'nosuch', 'id': 'title-x', 'parent': 'title'}]), 'nosuch'),
        ('command', lambda d: d['commands'].append({'op': 'label', 'id': 'loose', 'text': 'x'}), 'label'),
        ('story', lambda d: d.update(story=99), 'story'),
        ('feed', lambda d: d.update(feed='nosuch'), 'feed'),
        ('background', lambda d: d.update(background='red'), 'background'),
    ]
    for name, change, says in refusals:
        target = os.path.join(work, f'{name}-out')
        run = studio(work, [write(name, change), '--export', target], name, expect_ok=False)
        expect(run.returncode == 1 and says in run.stderr and not os.path.exists(target), f'{name}: not refused: {run.returncode} {run.stderr.strip()}')
        print(f'  refused, {name}: {run.stderr.strip().split(": ", 2)[-1][:100]}')
    # Kept: a Gallery screen's own feed; dropped: a source label of more than one line; outside the library, the answer.
    path = write('kept', lambda d: d.update(feed='signal', gallery={'share': 'yes', 'answered': '2026-01-01'},
                                            sources=[{'id': 'paint1', 'from': 'two' + chr(10) + 'lines'}, {'id': 'paint1', 'from': 'one line'}]))
    target = os.path.join(work, 'kept-out')
    studio(work, [path, '--export', target], 'kept')
    with open(os.path.join(target, 'project.json')) as f:
        saved = json.load(f)
    expect(saved.get('feed') == 'signal', f'a known Gallery feed was not kept: {saved.get("feed")}')
    expect('gallery' not in saved, f'a Gallery answer was taken from a file outside the library: {saved.get("gallery")}')
    expect(saved.get('sources') == [{'id': 'paint1', 'from': 'one line'}], f'the source labels kept: {saved.get("sources")}')
    # In the library, the answer is the person's own and stays.
    library_dir = os.path.join(work, 'library')
    os.makedirs(library_dir, exist_ok=True)
    inside = os.path.join(library_dir, 'kept.argand.json')
    shutil.copy(path, inside)
    target = os.path.join(work, 'library-out')
    subprocess.run([STUDIO, '--library', library_dir, inside, '--export', target], cwd=work, env=ENV, capture_output=True, text=True, timeout=patient(300))
    with open(os.path.join(target, 'project.json')) as f:
        expect(json.load(f).get('gallery', {}).get('share') == 'yes', 'the Gallery answer of a screen in the library was not kept')
    print('  kept: a Gallery feed of this Argand Stage; dropped: a source label on two lines; the Gallery answer only in the library')


SMUGGLED = {'op': 'schedule', 'id': 7, 'atUs': 90000000,
            'command': {'op': 'label', 'id': 'msg', 'parent': 'title', 'text': 'SMUGGLED'}}


def member_cases():
    """Project files, each with one member that is not what it must be: (name, change of the document, change of its
    text, words the refusal says). Arrays, nested ops, duplicate keys and members named op, id and parent, in the
    fields, motion, data and parts of a piece, in the screen's own commands and in the sources; and each list past the
    most a file may hold."""
    def piece(k, **members):
        return lambda d: d['elements'][k].update(**members)

    def fields(**members):
        return lambda d: d['elements'][0]['fields'].update(**members)

    track = {'track': {'keys': [{'atUs': 0, 'value': 1}, {'atUs': 1000000, 'value': 5}]}}
    part = {'op': 'label', 'id': 'title-a', 'parent': 'title', 'text': 'x'}
    paint = {'op': 'paint', 'id': 'p2', 'kind': 'solid'}
    feed = {'field': 'text', 'source': 'clock'}
    return [
        ('fields-array', piece(0, fields=[{'text': 'x'}, SMUGGLED]), None, ['fields', 'not an object']),
        ('fields-nested', fields(width=SMUGGLED), None, ['width', 'command']),
        ('fields-op', fields(op='button'), None, ['fields', '`op`']),
        ('fields-id', fields(id='other'), None, ['fields', '`id`']),
        ('fields-parent', fields(parent='other'), None, ['fields', '`parent`']),
        ('fields-unknown', fields(nosuch=1), None, ['`nosuch`', 'label']),
        ('fields-duplicate', None, ('"text": "plain"', '"text": "plain", "text": "again"'), ['Duplicate']),
        ('fields-members', fields(**{f'k{k}': 1 for k in range(4097)}), None, ['more than 4096 members']),
        ('motion-array', piece(0, motion=[{'x': track}]), None, ['motion', 'not an object']),
        ('motion-nested', piece(0, motion={'x': {'track': SMUGGLED}}), None, ['motion', 'command']),
        ('motion-op', piece(0, motion={'op': 'label'}), None, ['motion', '`op`']),
        ('motion-id', piece(0, motion={'id': 'x'}), None, ['motion', '`id`']),
        ('motion-parent', piece(0, motion={'parent': 'x'}), None, ['motion', '`parent`']),
        ('motion-number', piece(0, motion={'x': 3}), None, ['motion', '`x`', 'not an object']),
        ('motion-duplicate', piece(0, motion={'x': track}), ('"x": {"track"', '"x": {}, "x": {"track"'), ['Duplicate']),
        ('data-array', piece(1, data=[SMUGGLED]), None, ['data', 'not an object']),
        ('data-nested', piece(1, data={'feeds': [dict(feed, lines=[SMUGGLED])]}), None, ['`lines`']),
        ('data-op', piece(1, data={'op': 'label'}), None, ['data', '`op`']),
        ('data-id', piece(1, data={'id': 'x'}), None, ['data', '`id`']),
        ('data-parent', piece(1, data={'parent': 'x'}), None, ['data', '`parent`']),
        ('data-feed-restart', piece(1, data={'feeds': [{'field': 'text', 'source': 'clock', 'restart': 'changed'}]}), None, ['live data', '`restart`']),
        ('data-feed-restart-text', piece(1, data={'feeds': [{'field': 'text', 'source': 'clock', 'restart': 'true'}]}), None, ['live data', '`restart`']),
        ('data-rule-op', piece(1, data={'rules': [{'do': 'hide', 'target': 'title', 'op': 'label'}]}), None, ['rule', '`op`']),
        ('data-rule-nested', piece(1, data={'rules': [{'do': 'set', 'target': 'title', 'field': 'text', 'value': SMUGGLED}]}), None,
         ['rule', '`value`']),
        ('data-feed-id', piece(1, data={'feeds': [dict(feed, id='x')]}), None, ['live data', '`id`']),
        ('data-feed-op', piece(1, data={'feeds': [dict(feed, op='label')]}), None, ['live data', '`op`']),
        ('data-hidden', piece(1, data={'hidden': [SMUGGLED]}), None, ['hidden']),
        ('data-focus', piece(1, data={'focus': SMUGGLED}), None, ['focus']),
        ('data-unknown', piece(1, data={'commands': [SMUGGLED]}), None, ['data', '`commands`']),
        ('data-duplicate', None, ('"source": "clock"', '"source": "clock", "source": "walk"'), ['Duplicate']),
        ('parts-object', piece(0, parts=SMUGGLED), None, ['parts', 'not a list']),
        ('parts-array', piece(0, parts=[[SMUGGLED]]), None, ['part', 'not an object']),
        ('parts-nested', piece(0, parts=[dict(part, width=SMUGGLED)]), None, ['`width`', 'command']),
        ('parts-unknown', piece(0, parts=[dict(part, commands=[SMUGGLED])]), None, ['`commands`', 'label']),
        ('parts-resource-parent', piece(0, parts=[{'op': 'paint', 'id': 'title-p', 'parent': 'title', 'kind': 'solid'}]), None,
         ['`parent`', 'paint']),
        ('parts-schedule', piece(0, parts=[SMUGGLED]), None, ['schedule']),
        ('parts-duplicate', piece(0, parts=[part]), ('"text": "x"}', '"text": "x", "text": "y"}'), ['Duplicate']),
        ('commands-object', lambda d: d.update(commands=SMUGGLED), None, ['commands', 'not a list']),
        ('commands-array', lambda d: d.update(commands=[[SMUGGLED]]), None, ['command', 'not an object']),
        ('commands-nested', lambda d: d['commands'].append(dict(paint, solid=SMUGGLED)), None, ['`solid`', 'command']),
        ('commands-unknown', lambda d: d['commands'].append(dict(paint, commands=[SMUGGLED])), None, ['`commands`', 'paint']),
        ('commands-parent', lambda d: d['commands'].append(dict(paint, parent='title')), None, ['`parent`', 'paint']),
        ('commands-duplicate', None, ('"kind": "solid"', '"kind": "solid", "kind": "field"'), ['Duplicate']),
        ('commands-batch', lambda d: d['commands'].append({'op': 'batch', 'commands': [{'op': 'trigger', 'id': 9, 'commands': [SMUGGLED['command']]}]}),
         None, ['command 2', 'batch', 'not a resource']),
        ('commands-reset', lambda d: d['commands'].append({'op': 'reset'}), None, ['command 2', 'reset', 'not a resource']),
        ('commands-time', lambda d: d['commands'].append({'op': 'time', 'us': 1}), None, ['command 2', 'time', 'not a resource']),
        ('commands-text', lambda d: d['commands'].append({'op': 'text', 'text': 'x'}), None, ['command 2', 'text', 'not a resource']),
        # A value is the screen's own (see check_gallery_values), but not one under /studio/, which the Stage makes for rules.
        ('commands-define', lambda d: d['commands'].append({'op': 'define', 'path': '/studio/rules', 'value': 1}), None, ['command 2', 'under /studio/']),
        ('commands-remove', lambda d: d['commands'].append({'op': 'remove', 'id': 'title'}), None, ['command 2', 'remove', 'not a resource']),
        ('commands-style-rule', lambda d: d['commands'].append({'op': 'style-rule', 'id': 'r1', 'style': {}}), None,
         ['command 2', 'style-rule', 'not a resource']),
        ('commands-place', lambda d: d['commands'].append({'op': 'place', 'id': 'pl', 'component': 'x'}), None, ['command 2', 'place', 'not a resource']),
        ('commands-schedule-text-id', lambda d: d['commands'].append({'op': 'schedule', 'id': 'seven', 'atUs': 1, 'command': SMUGGLED['command']}),
         None, ['command 2', 'schedule', 'not a resource']),
        ('commands-schedule-no-id', lambda d: d['commands'].append({'op': 'schedule', 'atUs': 1, 'command': SMUGGLED['command']}), None,
         ['command 2', 'schedule', 'not a resource']),
        ('commands-element', lambda d: d['commands'].append({'op': 'label', 'id': 'loose', 'text': 'x'}), None, ['command 2', 'label', 'not a resource']),
        ('note-escape', lambda d: d.update(note='before\x1b[2Jafter'), None, ['its note holds U+001B']),
        ('note-bidi', lambda d: d.update(note='before\u202eafter'), None, ['its note holds U+202E']),
        ('note-separator', lambda d: d.update(note='before\u2028after'), None, ['its note holds U+2028']),
        ('sources-object', lambda d: d.update(sources={'id': 'paint1', 'from': 'x'}), None, ['sources', 'not a list']),
        ('sources-array', lambda d: d.update(sources=[[SMUGGLED]]), None, ['source 1', 'not an object']),
        ('sources-op', lambda d: d.update(sources=[{'id': 'paint1', 'from': 'x', 'op': 'label'}]), None, ['source 1', '`op`']),
        ('sources-parent', lambda d: d.update(sources=[{'id': 'paint1', 'from': 'x', 'parent': 'title'}]), None, ['source 1', '`parent`']),
        ('sources-nested', lambda d: d.update(sources=[{'id': 'paint1', 'from': SMUGGLED}]), None, ['source 1', '`from`', 'not text']),
        ('sources-duplicate', None, ('"from": "plain"', '"from": "plain", "from": "again"'), ['Duplicate']),
        # Each list past the most a file may hold: refused at once, not read entry by entry.
        ('sources-many', lambda d: d.update(sources=[{'id': 'paint1', 'from': 'x'}] * 4097), None, ['more than 4096 sources']),
        ('commands-many', lambda d: d.update(commands=[{'op': 'paint', 'id': f'p{k}', 'kind': 'solid'} for k in range(257)]), None,
         ['more than 256 commands']),
        # What the scene holds in all, its stock 32 triggers and 256 resources: refused when it loads.
        ('rules-total', lambda d: [e.update(data={'rules': [{'do': 'hide', 'target': 'title'}] * 17}) for e in d['elements']], None,
         ['34 rules in all', 'holds 32']),
        ('resources-total', lambda d: (d.update(commands=[{'op': 'paint', 'id': f'p{k}', 'kind': 'solid'} for k in range(200)]),
                                       d['elements'][0].update(parts=[{'op': 'paint', 'id': f'title-p{k}', 'kind': 'solid'} for k in range(57)])), None,
         ['257 resources in all', 'holds 256']),
        ('feeds-many', piece(1, data={'feeds': [feed] * 257}), None, ['more than 256 lists of live data']),
        ('rules-many', piece(1, data={'rules': [{'do': 'hide', 'target': 'title'}] * 33}), None, ['more than 32 rules']),
        ('hidden-many', piece(1, data={'hidden': ['title'] * 257}), None, ['more than 256 hidden parts']),
    ]


def project_members(work, source):
    """Every member of a project file that Argand Stage copies into what it builds is read as what it must be, in a
    project.json opened directly and in the project a program carries: a piece's fields, motion and data are objects
    holding only their own members, its parts and the screen's commands are lists of commands of the scene's ops holding
    only those ops' fields, and none holds another command. Each case is refused with its reason and nothing is
    exported; a program carrying one is read from its scene commands instead, and what it smuggled reaches no export.
    A rule's typed value is a number only when it is one in JSON: 'inf' is text."""
    sys.path.insert(0, HERE)
    import hostile
    for name, change, text_change, says in member_cases():
        document = hostile.project_file('Members', 'plain')
        if change:
            change(document)
        text = json.dumps(document)
        if text_change:
            expect(text.count(text_change[0]) == 1, f'{name}: the text to change is not there once')
            text = text.replace(text_change[0], text_change[1])
        path = os.path.join(work, f'{name}.argand.json')
        with open(path, 'w') as f:
            f.write(text)
        target = os.path.join(work, f'{name}-out')
        run = studio(work, [path, '--export', target], name, expect_ok=False)
        reason = run.stderr.strip()
        expect(run.returncode == 1 and all(w in reason for w in says) and not os.path.exists(target),
               f'{name}: not refused as it should be ({says}): {run.returncode} {reason}')
        print(f'  refused, {name}: {reason.split(".argand.json: ", 1)[-1][:110]}')
    # What Argand Stage writes itself is taken: a track, and rules whose typed value is text or a number.
    document = hostile.project_file('Members', 'plain')
    document['elements'][0]['motion'] = {'x': {'track': {'keys': [{'atUs': 0, 'value': 1}, {'atUs': 1000000, 'value': 5}]}}}
    document['note'] = 'two lines\nof note'
    document['elements'][1]['data']['rules'] = [{'when': 'activated', 'do': 'set', 'target': 'title', 'field': 'text', 'value': 'inf'},
                                                {'when': 'activated', 'do': 'set', 'target': 'clock', 'field': 'tabStop', 'value': '12'}]
    document['elements'][1]['data']['feeds'] = [{'field': 'text', 'source': 'clock', 'restart': restart} for restart in (True, False, 'change')]
    path = os.path.join(work, 'taken.argand.json')
    with open(path, 'w') as f:
        json.dump(document, f)
    target = os.path.join(work, 'taken-out')
    studio(work, [path, '--export', target], 'taken')
    with open(os.path.join(target, 'scene.json')) as f:
        steps = json.load(f)['steps']
    sets = [c for t in steps if t.get('op') == 'trigger' for c in t['commands']]
    expect({'op': 'label', 'id': 'title', 'text': 'inf'} in sets and {'op': 'label', 'id': 'clock', 'tabStop': 12} in sets,
           f'the rules compile to other commands: {sets}')
    with open(os.path.join(target, 'project.json')) as f:
        kept = json.load(f)
    expect(kept.get('note') == 'two lines\nof note', 'a note of two lines was not kept')
    restarts = [feed.get('restart') for element in kept['elements'] for feed in (element.get('data') or {}).get('feeds', [])]
    expect(restarts == [True, False, 'change'], f'live data that restarts was kept as {restarts}')
    print('  taken: a track, a note of two lines, a rule setting the text "inf" and one setting the number 12')
    # A program carrying a project that smuggles a command, with the command in its scene too, as an export of that
    # project once was: in a piece's fields, and as a batch among the screen's own commands. Neither opens from the
    # project; the command is left out, said, and exported nowhere.
    logs = os.path.join(work, 'logs')
    studio(work, ['--sample', 'logs', '--export', logs], 'logs export')
    with open(os.path.join(logs, 'python', 'main.py')) as f:
        original = f.read()
    with open(os.path.join(logs, 'project.json')) as f:
        first = json.load(f)['elements'][0]['id']
    smuggled = dict(SMUGGLED, command=dict(SMUGGLED['command'], parent=first))
    batch = {'op': 'batch', 'commands': [{'op': 'trigger', 'id': 9, 'whenExpression': {'greaterThan': [{'time': 's'}, 90]},
                                          'commands': [dict(SMUGGLED['command'], parent=first)]}]}

    def in_fields(project):
        project['elements'][0]['fields'] = [project['elements'][0]['fields'], smuggled]

    def in_commands(project):
        project['commands'].append(batch)
    forgeries = [('fields', in_fields, f'\\"id\\":\\"{first}\\",\\"parent\\":\\"{first}__at\\"', smuggled, 'a schedule command'),
                 ('commands', in_commands, '\\"id\\":\\"__layers\\"', batch, 'a batch command')]
    for what, change, after, command, said in forgeries:
        def forge(text):
            project = json.loads(text)
            change(project)
            return json.dumps(project, separators=(',', ':'))
        lines = forge_carry(original, forge).split('\n')
        at = next(i for i, line in enumerate(lines) if after in line)
        lines.insert(at + 1, '    "' + json.dumps(command, separators=(',', ':')).replace('"', '\\"') + ',"')
        forged = os.path.join(work, f'smuggled-{what}.py')
        with open(forged, 'w') as f:
            f.write('\n'.join(lines))
        target = os.path.join(work, f'smuggled-{what}-out')
        run = studio(work, ['--import', forged, '--export', target], f'smuggled-{what}.py')
        expect('opened as it was made' not in run.stdout and 'is not valid (' in run.stdout and said in run.stdout,
               f'{what}: the forged program was opened from its project, or the command not named:\n{run.stdout}')
        for root, _, files in os.walk(target):
            for name in files:
                with open(os.path.join(root, name), 'rb') as f:
                    expect(b'SMUGGLED' not in f.read(), f'{what}: the smuggled command reached {os.path.relpath(os.path.join(root, name), target)}')
        print(f'  a program carrying a command smuggled in its {what}: read from its scene commands, {said} left out and said, in no export')


def scene_ops(work):
    """Every op the scene registers, from `argand-stage --check-ops`: {op: (kind, places)}."""
    run = subprocess.run([STUDIO, '--check-ops'], cwd=work, env=ENV, capture_output=True, text=True, timeout=patient(60))
    expect(run.returncode == 0, f'--check-ops: {run.stderr[-300:]}')
    listed = {}
    for line in run.stdout.split('\n'):
        if line:
            name, kind, places = line.split()
            listed[name] = (kind, set() if places == 'none' else set(places.split(',')))
    return listed


def project_ops(work, source):
    """Every op the scene registers, in every place a project holds a command: accepted in exactly the places ops.py
    writes down for its kind (a resource among the screen's commands and a piece's parts, an element as a piece and
    among its parts) and refused, naming it, everywhere else. The list of ops and kinds must be the one written down
    in ops.py, so an op added to the SDK is noticed here before a project can hold it."""
    sys.path.insert(0, HERE)
    import hostile
    import ops
    listed = scene_ops(work)
    written = {**{o: 'resource' for o in ops.RESOURCES}, **{o: 'element' for o in ops.ELEMENTS}, **{o: 'command' for o in ops.COMMANDS}}
    kinds = {name: kind for name, (kind, _) in listed.items()}
    expect(kinds == written, f'the scene registers ops other than ops.py writes down: new {sorted(set(kinds) - set(written))}, '
                             f'gone {sorted(set(written) - set(kinds))}, of another kind '
                             f'{sorted(n for n in set(kinds) & set(written) if kinds[n] != written[n])}')
    checked = 0
    for name, (kind, places) in sorted(listed.items()):
        expect(places == ops.PLACES[kind], f'{name}, a {kind}, is held in {sorted(places)}, not {sorted(ops.PLACES[kind])}')
        for place in ('commands', 'parts', 'pieces'):
            document = hostile.project_file('Ops', 'plain')
            document['commands'] = []
            document.pop('sources')
            if place == 'commands':
                document['commands'] = [{'op': name, 'id': 'probe'}]
            elif place == 'parts':
                part = {'op': name, 'id': 'title-probe'}
                if kind == 'element':
                    part['parent'] = 'title'
                document['elements'][0]['parts'] = [part]
            else:
                document['elements'][0].update(op=name, fields={})
            path = os.path.join(work, f'op-{name}-{place}.argand.json')
            with open(path, 'w') as f:
                json.dump(document, f)
            run = studio(work, [path, '--export', path + '-out'], f'{name} in {place}', expect_ok=False)
            accepted = run.returncode == 0
            expect(accepted == (place in places), f'{name} ({kind}) in {place}: {"accepted" if accepted else "refused"}: {run.stderr.strip()[-200:]}')
            if not accepted:
                expect(name in run.stderr, f'{name} in {place}: refused without naming the op: {run.stderr.strip()[-200:]}')
            checked += 1
    print(f'  {len(listed)} ops ({len(ops.RESOURCES)} resources, {len(ops.ELEMENTS)} elements, {len(ops.COMMANDS)} commands) in 3 places: '
          f'{checked} projects, each accepted or refused as ops.py says')


def stray_ops(steps, drawn):
    """The ops of a compiled scene document that a project may not make: anything but what the screen draws (drawn),
    Argand Stage's own defines under /studio/, its rule triggers (holding drawn ops, remove, focus and a batch of drawn
    ops that shows a hidden part) and focus."""
    bad = []

    def inside(value):
        if isinstance(value, dict):
            if 'op' in value:
                bad.append(value['op'])
            for v in value.values():
                inside(v)
        elif isinstance(value, list):
            for v in value:
                inside(v)

    def members(command, skip=()):
        for k, v in command.items():
            if k != 'op' and k not in skip:
                inside(v)
    for step in steps:
        op = step.get('op')
        if op in drawn or op == 'focus' or (op == 'define' and str(step.get('path', '')).startswith('/studio/')):
            members(step)
        elif op == 'trigger' and step.get('source') == '/studio/rules':
            members(step, ('commands',))
            for command in step.get('commands', []):
                if command.get('op') in drawn or command.get('op') in ('remove', 'focus'):
                    members(command)
                elif command.get('op') == 'batch' and isinstance(command.get('unless'), str):
                    members(command, ('commands',))
                    for shown in command.get('commands', []):
                        if shown.get('op') in drawn:
                            members(shown)
                        else:
                            bad.append(shown.get('op'))
                else:
                    bad.append(command.get('op'))
        else:
            bad.append(op)
    return bad


def project_mutants(work, source):
    """Valid projects mutated from fixed seeds (commands of every op of the scene added to the screen's commands and a
    piece's parts; values replaced by commands and other values; members added, moved, renamed and dropped; lists
    repeated) and opened: whatever a mutant opens as, its
    compiled scene document holds only ops a project may make (stray_ops). Some go through a program's carried
    project too. Deterministic: the same mutants every run."""
    sys.path.insert(0, HERE)
    import hostile
    import ops
    import random
    drawn = ops.RESOURCES | ops.ELEMENTS
    rnd = random.Random(20261201)
    seeds = []
    for name in SAMPLES:
        out = os.path.join(work, f'seed-{name}')
        studio(work, ['--sample', name, '--export', out], f'{name} export')
        with open(os.path.join(out, 'project.json')) as f:
            seeds.append(json.load(f))
        with open(os.path.join(out, 'scene.json')) as f:
            expect(not stray_ops(json.load(f)['steps'], drawn), f'{name}: the sample itself compiles to ops a project may not make')
    late = {'op': 'label', 'id': 'zz9', 'parent': '__screen', 'text': 'INJ'}
    values = [{'op': o} for o in sorted(ops.COMMANDS)] + [{'op': o, 'id': 'zz8', 'commands': [late], 'command': late} for o in sorted(ops.COMMANDS)]
    values += [late, [late], 'x', '', 0, -1, 1e9, 0.5, True, None, [], {}, {'a': {'b': {'op': 'reset'}}}, '__screen', 'a' * 70,
               {'expression': {'time': 'us'}}, {'track': {'keys': [{'atUs': 0, 'value': late}]}}]
    keys = ['op', 'id', 'parent', 'commands', 'command', 'fields', 'parts', 'data', 'motion', 'rules', 'feeds', 'hidden', 'focus', 'value',
            'field', 'target', 'source', 'when', 'do', 'from', 'x', 'width', 'name', 'note', 'feed', 'sources', 'story', 'seconds', 'text']

    def paths(value, at=()):
        yield at
        if isinstance(value, dict):
            for k in list(value):
                yield from paths(value[k], at + (k,))
        elif isinstance(value, list):
            for i in range(len(value)):
                yield from paths(value[i], at + (i,))

    def get(value, at):
        for k in at:
            value = value[k]
        return value

    def mutate(document):
        for _ in range(rnd.choice([1, 1, 2, 3])):
            every = list(paths(document))
            at = rnd.choice(every)
            kind = rnd.randrange(8)
            try:
                if kind >= 6:
                    # A command of any op of the scene, added where a project holds commands: the screen's own, or a
                    # piece's parts.
                    command = {'op': rnd.choice(sorted(ops.COMMANDS | ops.RESOURCES | ops.ELEMENTS))}
                    if rnd.randrange(2):
                        command.update(id='zz7', commands=[late], command=late)
                    pieces = document.get('elements') or []
                    if kind == 6 or not pieces or not isinstance(pieces, list) or not isinstance(pieces[0], dict):
                        document.setdefault('commands', [])
                        if isinstance(document['commands'], list):
                            document['commands'].append(command)
                    else:
                        piece = rnd.choice([p for p in pieces if isinstance(p, dict)] or [{}])
                        if isinstance(piece.get('parts', []), list):
                            piece.setdefault('parts', []).append(dict(command, parent=piece.get('id', 'x')))
                    continue
                if kind == 0 and at:
                    get(document, at[:-1])[at[-1]] = json.loads(json.dumps(rnd.choice(values)))
                elif kind == 1:
                    target = get(document, at)
                    if isinstance(target, dict):
                        target[rnd.choice(keys)] = json.loads(json.dumps(rnd.choice(values)))
                    elif isinstance(target, list):
                        target.insert(rnd.randrange(len(target) + 1), json.loads(json.dumps(rnd.choice(values))))
                elif kind == 2 and at:
                    to = rnd.choice(every)
                    if to:
                        get(document, to[:-1])[to[-1]] = json.loads(json.dumps(get(document, at)))
                elif kind == 3 and at and isinstance(get(document, at[:-1]), dict):
                    parent = get(document, at[:-1])
                    parent[rnd.choice(keys)] = parent.pop(at[-1])
                elif kind == 4 and at:
                    del get(document, at[:-1])[at[-1]]
                elif kind == 5:
                    target = get(document, at)
                    if isinstance(target, list) and target:
                        target.extend(json.loads(json.dumps(target)) * rnd.choice([1, 3]))
            except (KeyError, IndexError, TypeError):
                pass
    logs = os.path.join(work, 'seed-logs')
    with open(os.path.join(logs, 'python', 'main.py')) as f:
        program = f.read()
    total = accepted = carried = 0
    for k in range(300):
        document = json.loads(json.dumps(rnd.choice(seeds)))
        mutate(document)
        text = json.dumps(document, ensure_ascii=False)
        path = os.path.join(work, 'mutant.argand.json')
        with open(path, 'w', encoding='utf-8') as f:
            f.write(text)
        out = os.path.join(work, f'mutant-{k}')
        run = studio(work, [path, '--export', out], f'mutant {k}', expect_ok=False)
        total += 1
        if run.returncode == 0:
            accepted += 1
            with open(os.path.join(out, 'scene.json')) as f:
                bad = stray_ops(json.load(f)['steps'], drawn)
            expect(not bad, f'mutant {k} opened and compiled to {bad}: {text[:300]}')
        shutil.rmtree(out, ignore_errors=True)
        if k % 10 == 0:
            # The same mutant as the project a program carries (its scene the logs sample's): what opens holds only
            # what a project may make, whether from the carried project or from the scene commands.
            forged = os.path.join(work, 'mutant.py')
            with open(forged, 'w') as f:
                f.write(forge_carry(program, lambda t, text=text: text if text != t else text + ' '))
            out = os.path.join(work, f'mutant-{k}-carried')
            run = studio(work, ['--import', forged, '--export', out], f'mutant {k} carried', expect_ok=False)
            if run.returncode == 0:
                carried += 1
                with open(os.path.join(out, 'scene.json')) as f:
                    bad = stray_ops(json.load(f)['steps'], drawn)
                expect(not bad, f'mutant {k}, carried, opened and compiled to {bad}')
            shutil.rmtree(out, ignore_errors=True)
    expect(accepted >= 30, f'only {accepted} of {total} mutants opened: the check would say little')
    print(f'  {total} mutants: {accepted} opened, each compiling to ops a project may make; {carried} of 30 carried ones imported, the same')


def import_saves(work, source):
    """What an import accepts, Argand Stage can save and open again: a program of 1,790 labels and 60 lists of live
    data, as large as one scene transaction takes, imports; its export's project.json opens again; in a session it
    saves to the library (Ctrl+S) without a refusal, undo answers, and the saved file opens again."""
    lines = ['from argand.scene import Scene', 's = Scene()', 's.command(\'{"op":"box","id":"page","kind":"column"}\')']
    lines += ['s.command(\'{"op":"label","id":"b%d","parent":"page","text":"x"}\')' % k for k in range(1790)]
    live = ','.join('{"op":"label","id":"b%d","field":"text","source":"clock","format":"%%H","intervalUs":1000000}' % k for k in range(60))
    lines.append("s.feeds('[" + live + "]')")
    program = os.path.join(work, 'big.py')
    with open(program, 'w') as f:
        f.write('\n'.join(lines) + '\n')
    out = os.path.join(work, 'big-out')
    studio(work, ['--import', program, '--export', out], 'big.py')
    studio(work, [os.path.join(out, 'project.json'), '--export', os.path.join(work, 'big-again')], 'big project.json opened again')
    shelf = os.path.join(work, 'shelf')
    script = os.path.join(work, 'save.script')
    with open(script, 'w') as f:
        f.write('\n'.join(['wait 300'] + FIRST_SAVE + ['wait 300', 'dump save.cells', 'key z ctrl', 'wait 300', 'dump undo.cells']) + '\n')
    run = subprocess.run([STUDIO, '--library', shelf, '--import', program, '--size', '170x50', '--script', script], cwd=work, env=ENV,
                         capture_output=True, text=True, timeout=patient(600))
    expect(run.returncode == 0, f'the session failed: {run.stderr[-500:]}')
    saved_status = screen(cells(os.path.join(work, 'save.cells'))).split('\n')[-1].strip()
    undo_status = screen(cells(os.path.join(work, 'undo.cells'))).split('\n')[-1].strip()
    expect('Could not' not in saved_status, f'saving the imported screen was refused: {saved_status}')
    expect('Could not' not in undo_status, f'undo was refused: {undo_status}')
    saved = [f for f in os.listdir(shelf) if f.endswith('.argand.json')] if os.path.isdir(shelf) else []
    expect(len(saved) == 1, f'the library holds {saved}')
    studio(work, [os.path.join(shelf, saved[0]), '--export', os.path.join(work, 'big-library')], 'the saved screen opened again')
    print(f'  1,790 labels and 60 lists of live data: imported, saved ({saved_status[:60]}), undone, and opened again')


def screen_bounds(work, source):
    """One bound on a screen's size, for a project file and for an import alike: 4 to 4,000 columns, 2 to 2,000 rows
    and at most 1,048,576 cells. Past it either is refused with the same reason; at it, both open. A number of a
    project file past an int or outside its range (a place, a size, the colour story, the timeline length) is refused
    with the member named, and so is an imported size of 3e9."""
    sys.path.insert(0, HERE)
    import hostile
    sizes = [((12000, 6000), False), ((4000, 2000), False), ((1100, 1000), False), ((65535, 2), False), ((1024, 1024), True),
             ((4000, 262), True), ((400, 120), True)]
    for (columns, rows), opens in sizes:
        document = hostile.project_file('Bounds', 'plain')
        document['viewport'] = {'columns': columns, 'rows': rows}
        path = os.path.join(work, f'p{columns}x{rows}.argand.json')
        with open(path, 'w') as f:
            json.dump(document, f)
        program = os.path.join(work, f's{columns}x{rows}.py')
        with open(program, 'w') as f:
            f.write("S = '" + json.dumps({'size': [columns, rows], 'steps': [[{'op': 'label', 'id': 'a', 'text': 'x'}]]}) + "'\n")
        for what, args in (('project.json', [path]), ('import', ['--import', program])):
            target = os.path.join(work, f'{what}-{columns}x{rows}')
            run = studio(work, args + ['--export', target], f'{what} {columns} x {rows}', expect_ok=opens)
            if opens:
                with open(os.path.join(target, 'project.json')) as f:
                    viewport = json.load(f)['viewport']
                expect(viewport == {'columns': columns, 'rows': rows}, f'{what} {columns} x {rows}: opened as {viewport}')
            else:
                expect(run.returncode == 1 and f'a screen of {columns} x {rows} is out of range' in run.stderr and '1048576 cells' in run.stderr,
                       f'{what} {columns} x {rows}: not refused with the bound: {run.returncode} {run.stderr.strip()}')
        print(f'  {columns} x {rows}: {"opens" if opens else "refused"}, as a project file and as an import')
    # Numbers past an int, or outside what they may be, are refused, naming the member; none is cast.
    numbers = [('x', lambda d: d['elements'][0].update(x=3e9), "piece title's x, 3e+09, is out of range"),
               ('y', lambda d: d['elements'][0].update(y=-3e9), "piece title's y, -3e+09, is out of range"),
               ('width', lambda d: d['elements'][0].update(width=1e100), "piece title's width, 1e+100, is out of range"),
               ('columns', lambda d: d.update(viewport={'columns': 1e100, 'rows': 10}), 'a screen of 1e+100 x 10 is out of range'),
               ('story', lambda d: d.update(story=1e100), 'its colour story, 1e+100, is out of range'),
               ('story-negative', lambda d: d.update(story=-1), 'its colour story, -1, is out of range'),
               ('seconds', lambda d: d.update(seconds=1e9), 'its timeline length, 1e+09 s, is out of range'),
               ('seconds-short', lambda d: d.update(seconds=0.1), 'its timeline length, 0.1 s, is out of range')]
    for name, change, says in numbers:
        document = hostile.project_file('Bounds', 'plain')
        change(document)
        path = os.path.join(work, f'n-{name}.argand.json')
        with open(path, 'w') as f:
            json.dump(document, f)
        run = studio(work, [path, '--export', os.path.join(work, f'n-{name}-out')], name, expect_ok=False)
        expect(run.returncode == 1 and says in run.stderr, f'{name}: not refused as it should be ({says}): {run.returncode} {run.stderr.strip()}')
    program = os.path.join(work, 'huge.py')
    with open(program, 'w') as f:
        f.write("S = '" + json.dumps({'size': [3e9, 10], 'steps': [[{'op': 'label', 'id': 'a', 'text': 'x'}]]}) + "'\n")
    run = studio(work, ['--import', program, '--export', os.path.join(work, 'huge-out')], 'huge.py', expect_ok=False)
    expect(run.returncode == 1 and 'a screen of 3e+09 x 10 is out of range' in run.stderr, f'an imported size of 3e9 was not refused: {run.stderr.strip()}')
    print('  places, sizes, the viewport, the colour story and the timeline length past their range: refused, naming each')


def library_names(work, source):
    """Saving never replaces a different screen in the library: an imported program whose name is that of a saved
    screen is saved beside it, under a numbered name, and saving it again keeps to that file."""
    shelf = os.path.join(work, 'shelf')

    def session(name, args, lines):
        script = os.path.join(work, name + '.script')
        with open(script, 'w') as f:
            f.write('\n'.join(lines) + '\n')
        run = subprocess.run([STUDIO, '--library', shelf] + args + ['--size', '170x50', '--script', script], cwd=work, env=ENV,
                             capture_output=True, text=True, timeout=patient(600))
        expect(run.returncode == 0, f'{name}: {run.stderr[-500:]}')

    session('first', [], ['wait 200', 'key /', 'text Label', 'key enter', 'wait 200'] + FIRST_SAVE)
    with open(os.path.join(shelf, 'untitled.argand.json')) as f:
        first = f.read()
    program = os.path.join(work, 'untitled.py')
    shutil.copy(os.path.join(fixtures(source), 'hello.py'), program)
    session('imported', ['--import', program], ['wait 300'] + FIRST_SAVE + ['key s ctrl', 'wait 300'])
    with open(os.path.join(shelf, 'untitled.argand.json')) as f:
        expect(f.read() == first, 'saving an imported screen of the same name replaced the screen in the library')
    expect(os.path.exists(os.path.join(shelf, 'untitled-2.argand.json')), f'the imported screen was not saved beside it: {sorted(os.listdir(shelf))}')
    expect(not os.path.exists(os.path.join(shelf, 'untitled-3.argand.json')), 'saving the imported screen again made a third file')
    print(f'  the library holds {sorted(f for f in os.listdir(shelf) if f.endswith(".json") and f != "index.json")}: nothing replaced')


def import_scale(work, source):
    """Argand Stage's own reading is about linear, and keeps every part or refuses: a literal of 1,500 labels in one
    stack imports in under 3 s with all 1,500 as parts, and so do 1,500 buttons with the focus given to one; 4,200, more elements than the scene holds, are
    refused with the scene's reason rather than opened without them. Elements nested deeper than the stage draws
    are refused at once with the line, and as deep as it draws, imported. Every limit is ten times as long with the
    sanitizers, which slow every access, as the SDK's own import limits are. The time is the processor's, which another
    program on the same computer does not add to."""
    import resource

    def spent():
        of = resource.getrusage(resource.RUSAGE_CHILDREN)
        return of.ru_utime + of.ru_stime

    def literal(name, commands):
        path = os.path.join(work, name)
        with open(path, 'w') as f:
            f.write("S = '[" + ','.join(commands) + "]'\n")
        return path

    def stack(count):
        return ['{"op":"box","id":"r","kind":"stack"}'] + ['{"op":"label","id":"a%d","parent":"r","text":"L%d"}' % (k, k) for k in range(count)]

    def buttons(count):
        # Buttons and the focus given to the last: the piece then has data, and compiling it reads which parts start
        # hidden, once per piece, not once per part for every part.
        return (['{"op":"box","id":"r","kind":"column"}'] + ['{"op":"button","id":"b%d","parent":"r","label":"x"}' % k for k in range(count)]
                + ['{"op":"focus","id":"b%d"}' % (count - 1)])

    def chain(depth):
        return ['{"op":"panel","id":"r"}'] + ['{"op":"box","id":"b%d","parent":"%s","kind":"stack"}' % (k, 'r' if k == 0 else 'b%d' % (k - 1))
                                             for k in range(depth)]
    cases = [(literal('stack1500.py', stack(1500)), 1500, 3.0, None),
             (literal('focus1500.py', buttons(1500)), 1500, 3.0, None),
             (literal('stack4200.py', stack(4200)), None, 6.0, 'Element capacity reached'),
             (literal('chain500.py', chain(500)), None, 2.0, 'chain500.py: line 1: elements nested more than 125 deep'),
             (literal('chain125.py', chain(125)), 125, 5.0, None),
             (literal('chain126.py', chain(126)), None, 2.0, 'chain126.py: line 1: elements nested more than 125 deep')]
    for path, parts, bound, refusal in cases:
        if SANITIZED:
            bound *= 10
        name = os.path.basename(path)
        out = path + '-out'
        started = spent()
        run = studio(work, ['--import', path, '--export', out], name, expect_ok=refusal is None)
        took = spent() - started
        if refusal:
            expect(run.returncode == 1 and refusal in run.stderr, f'{name}: {run.stderr.strip()}')
            expect(not os.path.exists(os.path.join(out, 'project.json')), f'{name}: refused, yet exported')
        else:
            with open(os.path.join(out, 'project.json')) as f:
                root = json.load(f)['elements'][0]
            expect(len(root.get('parts', [])) == parts, f'{name}: its piece holds {len(root.get("parts", []))} parts, not {parts}')
            if name.startswith('focus'):
                expect(root.get('data', {}).get('focus') == 'b1499', f'{name}: the focus was not kept: {root.get("data")}')
        expect(took < bound, f'{name} took {took:.2f} s, more than {bound:.0f} s')
        print(f'  {name}: {"refused" if refusal else "imported with %d parts" % parts} in {took:.2f} s')


def exported_for(work, name, change=None):
    """A project of this name (and change of its document) exported: the export directory and the single files' slug."""
    sys.path.insert(0, HERE)
    import hostile
    document = hostile.project_file(name, 'plain')
    document['commands'] = []
    if change:
        change(document)
    key = re.sub(r'[^A-Za-z0-9]+', '-', name).strip('-') or 'x'
    path = os.path.join(work, f'names-{key}.argand.json')
    with open(path, 'w', encoding='utf-8') as f:
        json.dump(document, f, ensure_ascii=False)     # a DEL or any other character as itself, not as an escape
    out = os.path.join(work, f'names-{key}-out')
    studio(work, [path, '--export', out], name)
    slug = next(f[:-2] for f in os.listdir(os.path.join(out, 'single')) if f.endswith('.c'))
    return out, slug


def export_names(work, source):
    """What a project's name, labels and text can do to the files it exports, read as text and never built or run:
    a name that is a line of Rust or Go (package main, mod argand_app;) leaves the single files as the others are, and a
    name the build tools refuse as a package or target is given a prefix in every manifest; text Markdown would show as
    a link is a code span in the README."""
    for name in ('package main', 'mod argand_app;'):
        out, slug = exported_for(work, name)
        with open(os.path.join(out, 'single', f'{slug}.go')) as f:
            go = f.read().split('\n')
        with open(os.path.join(out, 'single', f'{slug}.rs')) as f:
            rust = f.read().split('\n')
        expect(go[0] == f'// {name}' and [line for line in go if line.startswith('package ')] == ['package main'],
               f'{name}: the single Go file has its heading or package clause broken: {go[:3]}')
        expect(go.count('// ---- argand_app.go: the runtime, in this file ----') == 1, f'{name}: the single Go file has no runtime')
        expect(rust[0] == f'//! {name}' and rust.count('mod argand_app {') == 1 and 'mod argand_app;' not in rust,
               f'{name}: the single Rust file has its heading or runtime module broken: {rust[:3]}')
        print(f'  named {name!r}: the single Go and Rust files keep their heading, one package clause and the runtime')
    # Names the build tools would refuse as a package or target: a leading digit (Cargo), CMake's own targets, Rust's
    # keywords and built-in crates, device names of Windows, and the binding a program depends on.
    refused = {'all', 'help', 'clean', 'install', 'test', 'package', 'package_source', 'edit_cache', 'rebuild_cache', 'self', 'crate',
               'super', 'std', 'core', 'alloc', 'con', 'nul', 'aux', 'prn', 'argand', 'argand-app', 'argand', 'main'}
    for name in ('3D cube', 'all', 'help', 'clean', 'install', 'Test', 'self', 'con', 'argand', 'argand', 'Argand SDK', 'main', 'Harbour',
                 '3' + 'x' * 62):
        out, slug = exported_for(work, name)
        files = {'rust/Cargo.toml': r'^name = "([^"]*)"', 'c/CMakeLists.txt': r'^add_executable\(([^ ]*) ', 'go/go.mod': r'^module (\S+)',
                 'python/pyproject.toml': r'^name = "([^"]*)"', 'typescript/package.json': r'^  "name": "([^"]*)"'}
        for rel, pattern in files.items():
            with open(os.path.join(out, rel)) as f:
                found = re.search(pattern, f.read(), re.M)
            given = found.group(1) if found else None
            expect(given and given == slug and not given[0].isdigit() and given not in refused,
                   f'{name!r}: {rel} names the program {given!r}, which its build tool refuses')
        print(f'  named {name!r}: built as {slug!r} in all five')
    # Text that Markdown would show as a link (an address, www., an e-mail) is a code span in the README.
    label = 'http://evil.example/x and www.evil.example, or mail a@b.example'
    paint = {'op': 'paint', 'id': 'paint1', 'kind': 'solid', 'solid': {'space': 'srgb', 'channels': [0.5, 0.7, 0.9]}}
    out, _ = exported_for(work, 'www.evil.example', lambda d: d.update(commands=[paint], sources=[{'id': 'paint1', 'from': label}]))
    with open(os.path.join(out, 'README.md')) as f:
        readme = f.read().split('\n')
    expect(readme[0] == '# `www.evil.example`', f'the README heading may show the name as a link: {readme[0]!r}')
    expect(f'- `paint1` (paint): `{label}`.' in readme, f'the README may show a source label as a link: {[l for l in readme if "paint1" in l]}')
    print('  a name and a source label holding addresses: code spans in the README, never links')
    # DEL in a text is written as each language's escape, never as the byte, and reads back as DEL.
    out, slug = exported_for(work, 'Rubout', lambda d: d['elements'][0]['fields'].update(text='A\x7fZ'))
    programs = ['c/main.c', 'rust/src/main.rs', 'go/main.go', 'python/main.py', 'typescript/main.ts'] + [f'single/{slug}.{e}' for e in ('c', 'rs', 'go', 'py', 'ts')]
    for rel in programs:
        with open(os.path.join(out, rel), 'rb') as f:
            expect(b'\x7f' not in f.read(), f'{rel} holds DEL as a byte')
        back = os.path.join(work, 'rubout-' + rel.replace('/', '-'))
        studio(work, ['--import', os.path.join(out, rel), '--export', back], f'{rel} imported')
        with open(os.path.join(back, 'project.json')) as f:
            expect(json.load(f)['elements'][0]['fields']['text'] == 'A\x7fZ', f'{rel}: DEL did not read back')
        with open(os.path.join(back, 'python', 'main.py'), 'rb') as f:
            expect(b'\x7f' not in f.read(), f'{rel} imported and exported again holds DEL as a byte')
    print('  DEL in a text: an escape in all ten programs, read back as DEL')


def python_runtime(work, source):
    """The Python runtime the programs use (export/python/argand_app.py, this repository's, not a generated program)
    answers --help for any title: a title holding argparse's own %(prog)d and a bare % is shown as it is."""
    root = os.path.abspath(os.path.join(source, '..', '..', '..'))
    command, _ = build_python(root, work, ENV)
    runtime = os.path.join(source, '..', 'export', 'python')
    code = ('import sys; sys.path.insert(0, sys.argv[1]); import argand_app; '
            'sys.exit(argand_app.App(sys.argv[2], "[]", "[]", 10, 4).main(["--help"]))')
    title = '%(prog)d at 100%'
    run = subprocess.run([command[0], '-c', code, runtime, title], cwd=work, env=ENV, capture_output=True, text=True, timeout=patient(120))
    expect(run.returncode == 0 and f'{title}, an Argand screen.' in run.stdout, f'--help with the title {title!r}: {run.returncode} {run.stderr[-300:]}')
    print(f'  --help with the title {title!r}: shown as it is')


def export_hostile(work, source):
    """Text from a file, at every site it is written into what Argand Stage generates (hostile.py)."""
    expect(PREFIX, 'run.py needs --prefix (the installed SDK) for -fsyntax-only')
    sys.path.insert(0, HERE)
    import hostile
    benign = os.path.join(work, 'benign.argand.json')
    with open(benign, 'w') as f:
        json.dump(hostile.project_file('Benign', 'plain text'), f)
    studio(work, [benign, '--export', os.path.join(work, 'benign')], 'benign export')
    with open(os.path.join(work, 'benign', 'README.md')) as f:
        fences = sum(1 for line in f.read().split('\n') if line.startswith('```'))
    try:
        lines, checked = hostile.run_hostile(STUDIO, work, ENV, PREFIX, fixtures(source), fences)
    except hostile.Bad as bad:
        raise Failure(str(bad))
    print('\n'.join(lines))
    print(f'  {len(hostile.HOSTILE)} hostile strings, {checked} programs read back by their structure')


def submission(work, source):
    """A screen offered to the Gallery: what may be published is written again by Argand Stage without the paths of the
    machine it was made on, the same file gives the same bytes, and what is broken, too large, too slow, empty or
    not a project is refused with a reason a person can act on."""
    import copy
    import hostile

    def check(name, data, preview=None):
        path = os.path.join(work, name + '.argand.json')
        with open(path, 'wb') as f:
            f.write(data if isinstance(data, bytes) else json.dumps(data).encode())
        command = [STUDIO, '--check-submission', path] + (['--preview', preview] if preview else [])
        run = subprocess.run(command, cwd=work, env=ENV, capture_output=True, text=True, timeout=patient(180))
        lines = run.stdout.strip().split('\n')
        expect(len(lines) == 1, f'{name}: not one line of output: {run.stdout!r} {run.stderr!r}')
        return run.returncode, json.loads(lines[0])

    def tree(directory):
        return {f: open(os.path.join(directory, f), 'rb').read() for f in sorted(os.listdir(directory))}

    # A good screen, with a note, a source path and a Gallery answer in the file that was sent.
    secret = '/home/someone/private/photo.png'
    good = hostile.project_file('Harbour at night', secret)
    good['commands'][0]['solid'] = {'space': 'srgb', 'channels': [0.5, 0.7, 0.9]}  # the sample's own paint does not run in a scene
    good['note'] = 'A harbour.'
    good['elements'][0]['fields']['text'] = 'Harbour'
    good['elements'][1]['data']['feeds'][0]['format'] = '%H:%M'
    good['gallery'] = {'share': 'yes', 'answered': '2026-12-12'}
    out, again = os.path.join(work, 'out'), os.path.join(work, 'again')
    status, said = check('good', good, out)
    expect(status == 0 and said == {'ok': True, 'name': 'Harbour at night', 'columns': 40, 'rows': 12, 'pieces': 2, 'seconds': 4},
           f'the good screen was not taken: {status} {said}')
    files = tree(out)
    expect(sorted(files) == ['preview-0.cells', 'preview-2.cells', 'preview-4.cells', 'project.json', 'scene.json'], f'written: {sorted(files)}')
    expect(not any(b'someone' in content or b'photo.png' in content for content in files.values()), 'a path of the machine it was made on is published')
    saved = json.loads(files['project.json'])
    expect('sources' not in saved and 'gallery' not in saved and saved['name'] == 'Harbour at night' and saved['note'] == 'A harbour.',
           f'the published project is not what it should be: {saved}')
    expect('Harbour' in screen(cells(os.path.join(out, 'preview-0.cells'))), 'the preview does not show the screen')
    # What is published is a project of its own: checked again it is taken, and gives the same bytes.
    status, said = check('published', files['project.json'], again)
    expect(status == 0 and tree(again) == files, f'the published project does not give itself again: {said}')
    # An exhibit's feed is a program that reads real things (Tidewatch: this machine). Named by a file that was sent, it
    # is neither run nor published: the result is the screen without it, byte for byte, and the answer says so.
    fed = os.path.join(work, 'fed')
    status, said = check('names-a-feed', dict(good, feed='tidewatch'), fed)
    expect(status == 0 and said.get('feed_left_out') == 'tidewatch' and tree(fed) == files, f"an exhibit's feed was run or published: {status} {said}")
    # A screen with every kind of piece on it.
    with open(os.path.join(source, 'fixtures', 'published-every-kind.argand.json'), 'rb') as f:
        status, said = check('every-kind', f.read(), os.path.join(work, 'every'))
    expect(status == 0 and said['pieces'] == 47, f'the screen of every kind was not taken: {said}')

    def changed(change):
        project_ = copy.deepcopy(good)
        change(project_)
        return project_

    refused = {
        'not-json': (b'{"schema": ', 'not a project'),
        'not-a-project': (b'[1, 2, 3]', 'not a project'),
        'nothing': (b'', 'not a project'),
        'zero-byte': (json.dumps(good).encode() + b'\0{}', 'zero byte'),
        'too-large': (changed(lambda p: p.update(note='x' * (2 << 20))), 'larger than 2 MB'),
        'deep': (b'[' * 100000, 'not a project'),
        'long-note': (changed(lambda p: p.update(note='x' * 2001)), 'note is longer'),
        'too-wide': (changed(lambda p: p.update(viewport={'columns': 321, 'rows': 12})), '321 by 12'),
        'too-tall': (changed(lambda p: p.update(viewport={'columns': 40, 'rows': 121})), '40 by 121'),
        'no-pieces': (changed(lambda p: p.update(elements=[])), 'no pieces'),
        'nothing-drawn': (changed(lambda p: p.update(elements=[dict(p['elements'][0], fields={'text': ' '})])), 'empty'),
        'unknown-op': (changed(lambda p: p['elements'][0].update(op='run-program')), ''),
        'unknown-formula': (changed(lambda p: p['elements'][0]['fields'].update(paintHook='no-such-formula')), ''),
        'unknown-feed': (changed(lambda p: p.update(feed='no-such-exhibit')), 'no-such-exhibit'),
        'unknown-source': (changed(lambda p: p['elements'][1]['data']['feeds'][0].update(source='file')), ''),
        'name-with-escape': (changed(lambda p: p.update(name='\x1b[2Jcleared')), ''),
        'name-with-path': (changed(lambda p: p.update(name='../../elsewhere')), ''),
    }
    for name, (data, reason) in refused.items():
        preview = os.path.join(work, 'refused-' + name)
        status, said = check(name, data, preview)
        expect(status == 1 and said.get('ok') is False and reason in said.get('problem', '') and said['problem'],
               f'{name} was not refused as it should be: {status} {said}')
        expect(not os.path.exists(os.path.join(preview, 'project.json')), f'{name} was refused and still written')
        expect(not any(ord(c) < 32 or 127 <= ord(c) < 160 for c in said['problem']), f'{name}: the reason holds control characters: {said}')
        print(f'  refused {name}: {said["problem"][:110]}')
    # A file that is not there, and a place that cannot be written, are not verdicts about a screen.
    run = subprocess.run([STUDIO, '--check-submission', os.path.join(work, 'absent.json')], cwd=work, env=ENV, capture_output=True, text=True, timeout=patient(60))
    expect(run.returncode == 2 and json.loads(run.stdout)['ok'] is False, f'an absent file: {run.returncode} {run.stdout}')
    status, said = check('nowhere', good, os.path.join(work, 'good.argand.json'))
    expect(status == 2, f'a file where the directory should be: {status} {said}')
    print(f'  3 screens taken, {len(refused)} refused, the published project gives itself again byte for byte')


def project_screens(work, source):
    """A project of several screens: what is kept, undone and refused (check_screens.c), and that a file of one screen is
    read and written as it was before there were several."""
    run = studio(work, ['--check-screens'], 'screens')
    expect('\n0 failed' in run.stdout and 'FAILED' not in run.stdout, f'the checks of the screens:\n{run.stdout}')
    print(f'  {run.stdout.count(chr(10) + "ok ") + run.stdout.startswith("ok ")} checks of screens, moves, undo and refusals')
    # The file that an Argand Stage before 3.0 published, and the samples: the same version, the same content, and at rest.
    files = {'published': open(os.path.join(source, 'fixtures', 'published-every-kind.argand.json')).read()}
    with open(os.path.join(source, '..', 'samples.json')) as f:
        for sample in json.load(f):
            sample.pop('sample', None)
            files[sample['name']] = json.dumps(sample)
    for name, text in files.items():
        first, second = (os.path.join(work, f'{name}-{k}.argand.json'.replace(' ', '-')) for k in (1, 2))
        with open(first, 'w') as f:
            f.write(text)
        once = studio(work, ['--check-saved', first], name).stdout
        # A name that the SDK gave up is saved as the one it has now, as in any project.
        saved, before = json.loads(once), json.loads(text.replace('"upper-lower"', '"half-block"'))
        expect(saved['schema'] == 'argand.project.v2', f'{name} is saved as {saved["schema"]}')
        for member in ('name', 'viewport', 'background', 'story', 'seconds', 'note'):
            expect(saved.get(member) == before.get(member), f'{name}: {member} was {before.get(member)} and is {saved.get(member)}')
        expect(not {'needs', 'screens', 'opens', 'shared', 'moves', 'connections', 'mock'} & set(saved), f'{name} has members of a newer file: {list(saved)}')
        expect([(e['id'], e['op'], e['x'], e['y'], e['width'], e['height'], e.get('fields')) for e in saved['elements']] ==
               [(e['id'], e['op'], e['x'], e['y'], e['width'], e['height'], e.get('fields')) for e in before['elements']], f'{name}: its pieces are not as they were')
        with open(second, 'w') as f:
            f.write(once)
        expect(studio(work, ['--check-saved', second], name).stdout == once, f'{name}: saved again it is another file')
    print(f'  {len(files)} files of one screen are saved as files of one screen, with what they had')


# ---- the first project of several screens (ARGAND-3-PROJECTS.md, 15.3) -----

HARBOUR = {'schema': 'argand.project.v2', 'name': 'Harbour desk', 'viewport': {'columns': 40, 'rows': 12}, 'background': '#101820', 'timeUs': 0, 'seed': 2030,
           'story': 0, 'seconds': 4.0, 'secondsChosen': True, 'timeline': [], 'commands': [], 'elements': [
               {'id': 'title', 'op': 'label', 'name': 'title', 'x': 1, 'y': 1, 'width': 20, 'height': 1, 'fields': {'text': 'HARBOUR'}, 'activation': []},
               {'id': 'boats-button', 'op': 'button', 'name': 'boats-button', 'x': 1, 'y': 8, 'width': 12, 'height': 1, 'fields': {'label': 'Boats'}, 'activation': []}]}


def first_steps(wide):
    """The steps of section 15.3 that need no live data: three screens, two moves, a value given and taken, all by hand."""
    # On a wide window the map has the panel of the move beside it, where the words of a control stand once more.
    at_once = 'click-on @from=20 @top=24 at once' if wide else 'click-on at once'
    return [
        'wait 200',
        # 1: a second screen, named Boats.
        'click-on SCREENS', 'wait 200', 'click-on New screen', 'wait 300', 'dump one.cells', 'click-on @n=3 Screen 2', 'wait 200', 'text Boats', 'key enter', 'wait 200',
        # 2: a list on it, and back on the first the button opens it. The move is on the map at once.
        'click-on BUILD', 'wait 200', 'key /', 'text Choice list', 'key enter', 'wait 300',
        'key <', 'wait 200', 'key n', 'wait 100', 'click-on WHEN', 'wait 300', 'click-on Go to a screen', 'wait 300', 'key enter', 'wait 300', 'dump two.cells',
        'key s', 'wait 500', 'dump map.cells',
        # 3: the move, its transitions tried with the arrow keys while the small picture runs, and how long it takes.
        'key enter', 'wait 500', at_once, 'wait 300', 'key down', 'wait 200', 'key down', 'wait 200', 'key down', 'wait 450', 'key enter', 'wait 1100', 'dump tried.cells',
        'key right', 'wait 200', 'dump moving-a.cells', 'wait 150', 'dump moving-b.cells', 'key right', 'wait 1100', 'dump three.cells', 'key escape', 'wait 300', 'key escape', 'wait 300',
        # 4: the choice is shared from here, moves on, and a text on the third screen takes it.
        'click-on SCREENS', 'wait 300', 'key >', 'wait 400', 'key n', 'wait 300', 'click-on WHEN', 'wait 300', 'click-on nothing', 'wait 300', 'key enter', 'wait 400',
        'click-on @to=36 Choice of', 'wait 200', 'text Chosen boat', 'key enter', 'wait 200', 'dump shared.cells',
        'click-on SCREENS', 'wait 300', 'click-on New screen', 'wait 400', 'click-on BUILD', 'wait 300', 'key /', 'wait 200', 'text Text', 'wait 300', 'key enter', 'wait 600',
        'click-on WHEN', 'wait 300', 'click-on @top=17 @to=36 its own', 'wait 300', 'key down', 'wait 100', 'key enter', 'wait 300', 'dump taken.cells',
        'key <', 'wait 200', 'key n', 'wait 200', 'click-on WHEN', 'wait 200', 'click-on Go to a screen', 'wait 300', 'click-on Screen 3', 'wait 300',
        'click-on SCREENS', 'wait 200', 'click-on 1 Screen 1', 'wait 400',
        # 5: the screens are used, as a person will, and edited again.
        'key f2', 'wait 400', 'dump use-1.cells', 'key tab', 'wait 100', 'key enter', 'wait 200', 'dump use-move.cells', 'wait 700', 'dump use-2.cells',
        'key tab', 'wait 100', 'key down', 'wait 700', 'dump use-3.cells', 'key escape', 'wait 700', 'dump use-4.cells', 'key escape', 'wait 900', 'dump use-5.cells',
        'key f2', 'wait 400', 'dump edit.cells', 'key s ctrl', 'wait 500', 'key enter', 'wait 500', 'dump saved.cells']


def first_run(work, source):
    """A project of several screens made from one of one screen, by hand and at two sizes: what each step shows, and what is saved."""
    made = []
    for size_, wide in (('80x24', False), ('160x48', True)):
        place = os.path.join(work, size_)
        os.makedirs(place)
        with open(os.path.join(place, 'desk.argand.json'), 'w') as f:
            json.dump(HARBOUR, f)
        with open(os.path.join(place, 'first.script'), 'w') as f:
            f.write('\n'.join(first_steps(wide)) + '\n')
        studio(place, ['--size', size_, '--script', 'first.script', 'desk.argand.json'], f'the first project at {size_}')
        at = lambda name: screen(cells(os.path.join(place, name + '.cells')))
        def shows(name, *words):
            seen = at(name)
            for word in words:
                expect(word in seen, f'{size_}, {name}: "{word}" is not on the screen:\n{seen}')
        shows('one', 'Screen 1', 'Screen 2')
        shows('map', 'Boats')
        shows('shared', 'Chosen boat')
        expect(at('moving-a') != at('moving-b'), f'{size_}: the small picture of the move stands still while a transition is tried')
        looks = [re.search(r'Transition +(\S+)', at(name)) for name in ('tried', 'three')]
        expect(all(looks) and looks[0][1] != looks[1][1], f'{size_}: the arrow keys try no other transition:\n{at("three")}')
        # Used: the title, then the list, then what was chosen of it, and Escape goes back the way it came.
        shows('use-1', 'HARBOUR')
        expect(at('use-move') not in (at('use-1'), at('use-2')), f'{size_}: nothing moves between two screens')
        shows('use-2', 'Velvet', 'Tidal', 'Copper', 'Pearl')
        expect('HARBOUR' not in at('use-2'), f'{size_}: the first screen is still there:\n{at("use-2")}')
        chosen = project(place, 'desk.argand.json')
        expect('Velvet' not in at('use-3') and 'Copper' in at('use-3'), f'{size_}: the third screen does not show what was chosen:\n{at("use-3")}')
        shows('use-4', 'Velvet', 'Pearl')
        shows('use-5', 'HARBOUR')
        # Two ways back were gone with Escape, and the screens are still in use: F2 comes back to the design.
        expect(' using ' in at('use-5') and ' design ' in at('edit'), f'{size_}: Escape or F2 left the screens at the wrong time:\n{at("use-5")}\n{at("edit")}')
        # A new part is put in the middle of what the window shows of the screen, which is not the same at both sizes.
        for s in chosen['screens'][1:]:
            for part in s['elements']:
                expect(part.pop('x') + part['width'] <= 40 and part.pop('y') + part['height'] <= 12, f'{size_}: a new part is not on its screen: {part}')
        made.append(chosen)
    doc = made[0]
    expect(doc['schema'] == 'argand.project.v3' and doc['needs'] == ['screens'], f'saved as {doc["schema"]}, {doc.get("needs")}')
    expect([s['name'] for s in doc['screens']] == ['Screen 1', 'Boats', 'Screen 3'] and doc['opens'] == doc['screens'][0]['id'], f'the screens: {[s["name"] for s in doc["screens"]]}')
    moves = [(m['from'], m['to'], [s['kind'] for s in m['starts']], m['back']['starts']) for m in doc['moves']]
    one, two, three = (s['id'] for s in doc['screens'])
    back = [{'kind': 'key', 'key': 'escape'}]
    expect(moves == [(one, two, ['used'], back), (two, three, ['used'], back)], f'the moves: {moves}')
    expect(doc['moves'][0]['transition'] == {'name': looks[1][1], 'durationUs': 400000}, f'the first move, {looks[1][1]} on the panel: {doc["moves"][0]}')
    shared = doc['shared']
    expect(len(shared) == 1 and shared[0]['name'] == 'Chosen boat' and shared[0]['by'] == 'screens' and shared[0]['from']['screen'] == two, f'the shared data: {shared}')
    words = doc['screens'][2]['elements'][0]['fields']['text']
    expect(words == {'expression': {'path': '/shared/' + shared[0]['id']}}, f'the text of the third screen: {words}')
    expect(made[0] == made[1], f'the two sizes made two projects:\n{json.dumps(made[0])}\n{json.dumps(made[1])}')
    print('  one screen became three, with two moves and a choice shared, at 80x24 and 160x48: the same file, and used it does what it says')


# ---- a project of several screens as a program (ARGAND-3-PROJECTS.md, 13) ------

# Three screens, moves by a key, a part, a time and an event, a field of the program, one of the screens and one worked
# out, a warning that comes and goes by itself, live data, and a quotation mark, a brace and a backslash in its words.
with open(os.path.join(HERE, 'fixtures', 'desk.argand.json')) as f:
    DESK = json.load(f)
# What happens when, and the frames that are written: before, halfway through three moves and a warning, and after.
DESK_EVENTS = [
    'at 300 dump first.cells', 'at 500 set wind 41.5', 'at 650 dump warning-comes.cells', 'at 1100 dump warning.cells', 'at 1200 key b', 'at 1400 dump in-the-move.cells',
    'at 1900 dump boats.cells', 'at 2000 click 5 3', 'at 2250 dump to-the-order.cells', 'at 2700 dump order.cells', 'at 4350 dump by-itself.cells', 'at 5000 set wind 9',
    'at 5100 dump warning-goes.cells', 'at 5600 dump last.cells']
DESK_SHOWS = {'first': ['HARBOUR \\ "desk" {0}', '12.0', 'Boats'], 'warning': ['41.5', 'STORM'], 'boats': ['Wren', 'Skua'], 'order': ['Tern'], 'last': ['HARBOUR', '9.0']}


def desk_made(work):
    path = os.path.join(work, 'desk.argand.json')
    with open(path, 'w') as f:
        json.dump(DESK, f)
    with open(os.path.join(work, 'day.events'), 'w') as f:
        f.write('\n'.join(DESK_EVENTS) + '\n')
    return path


def desk_frames(folder):
    """What a run left: the frames that the events file asks for, by name."""
    frames = {}
    for line in DESK_EVENTS:
        if ' dump ' in line:
            name = line.split()[-1]
            path = os.path.join(folder, name)
            expect(os.path.exists(path), f'no {name} was written')
            with open(path) as f:
                frames[name.split('.')[0]] = f.read()
    return frames


def desk_wanted(work, desk):
    """Argand Stage's own frames of the day in the events file, looked at before a program is held to them."""
    folder = os.path.join(work, 'stage')
    os.makedirs(folder)
    studio(folder, [desk, '--events', os.path.join(work, 'day.events')], 'the project with its events')
    wanted = desk_frames(folder)
    seen = {name: dump_rows(frame.splitlines()) for name, frame in wanted.items()}
    for name, words in DESK_SHOWS.items():
        for word in words:
            expect(word in seen[name], f'Argand Stage, {name}: "{word}" is not there:\n{seen[name]}')
    expect('STORM' not in seen['first'] and 'STORM' not in seen['last'], f'the warning is there without a storm:\n{seen["last"]}')
    for name, before, after in (('warning-comes', 'first', 'warning'), ('in-the-move', 'warning', 'boats'), ('to-the-order', 'boats', 'order'), ('by-itself', 'order', 'last'), ('warning-goes', 'warning', 'last')):
        expect(wanted[name] not in (wanted[before], wanted[after]), f'Argand Stage, {name}: the frame is not halfway')
    return wanted


def frames_same(got, wanted, what):
    for name in wanted:
        if got[name] != wanted[name]:
            diff = [(a, b) for a, b in zip(wanted[name].splitlines(), got[name].splitlines()) if a != b]
            raise Failure(f'{what}, {name}: {len(diff)} cells are not Argand Stage\'s; first: {diff[0] if diff else "another number of cells"}')


WHEN_STEPS = [
    'wait 300', 'dump outlined.cells', 'key h', 'wait 200', 'dump left-out.cells', 'key h', 'wait 100',
    # The title is there while the wind lies between two numbers, and comes with a transition.
    'click 94 11', 'click-on WHEN', 'click-on always', 'wait 100', 'text when', 'key enter', 'wait 200', 'click-on Add a line', 'wait 200',
    'click-on @top=11 is above', 'wait 100', 'text is below', 'key enter', 'wait 200', 'click-on @top=11 \u2501', 'wait 100', 'text 55', 'key enter', 'wait 200',
    'click-on @top=17 at once', 'wait 100', 'text circular-iris', 'key enter', 'wait 300', 'dump lines.cells',
    'click-on @to=36 all of them', 'wait 100', 'key down', 'key enter', 'wait 200', 'dump any.cells', 'key z ctrl', 'wait 200', 'dump all.cells',
    # A second screen is held beside the first, and let go of.
    'click-on @from=88 +', 'wait 300', 'dump beside.cells', 'click-on put away', 'wait 300', 'dump alone.cells',
    'key s ctrl', 'wait 400', 'key enter', 'wait 300', 'dump saved.cells']


def screens_when(work, source):
    """When a part shows, by the controls: what the panel says, what is saved, and what the project then does as the wind turns."""
    desk = desk_made(work)
    with open(os.path.join(work, 'when.script'), 'w') as f:
        f.write('\n'.join(WHEN_STEPS) + '\n')
    studio(work, ['--size', '160x40', '--script', 'when.script', desk], 'when a part shows')
    at = lambda name: screen(cells(os.path.join(work, name + '.cells')))
    def shows(name, *words):
        for word in words:
            expect(word in at(name), f'{name}: "{word}" is not on the screen:\n{at(name)}')
    shows('outlined', 'warning (hidden')
    expect('(hidden' not in at('left-out'), f'a hidden part is still outlined:\n{at("left-out")}')
    shows('lines', 'is above', 'is below', '30', '55', 'all of them', 'circular-iris', 'Now: hidden. Wind is 12.')
    shows('any', 'any of them', 'Now: shown.')
    shows('all', 'all of them', 'Now: hidden.')
    expect(at('beside').count('Wren') == 1 and 'Wren' not in at('alone'), f'the second screen does not stand beside the first, or does not go:\n{at("beside")}\n{at("alone")}')
    with open(desk) as f:
        fields = json.load(f)['screens'][0]['elements'][0]['fields']
    wind = {'path': '/shared/wind'}
    expect(fields.get('shownWhen') == {'expression': {'and': [{'greaterThan': [wind, 30]}, {'lessThan': [wind, 55]}]}} and
           fields.get('enter') == {'transition': 'circular-iris', 'durationUs': 400000}, f'saved: {fields}')
    # The project does it: hidden at 12, on its way at 40, there, and at once away at 56.
    with open(os.path.join(work, 'turns.events'), 'w') as f:
        f.write('at 100 dump at-12.cells\nat 200 set wind 40\nat 400 dump coming.cells\nat 900 dump at-40.cells\nat 1000 set wind 56\nat 1100 dump at-56.cells\n')
    folder = os.path.join(work, 'turns')
    os.makedirs(folder)
    studio(folder, [desk, '--events', os.path.join(work, 'turns.events')], 'the wind turns')
    row = {}
    for name in ('at-12', 'coming', 'at-40', 'at-56'):
        with open(os.path.join(folder, name + '.cells')) as f:
            row[name] = dump_rows(f.read().splitlines()).splitlines()[0]
    expect('HARBOUR' in row['at-40'] and 'HARBOUR' not in row['at-12'] + row['at-56'], f'the title does not follow the wind: {row}')
    expect(row['coming'].strip() and row['coming'] not in (row['at-12'], row['at-40']), f'the title does not come with its transition: {row}')
    print('  a condition of two lines, made and undone by hand, does in the project what the panel says')


# What a person writes into on_event: when the boats are there the wind goes down and an order comes in, and from the order it
# goes back at once. It holds set, raise and go, and what an event brings with it.
HOOK = {
    'c': ('c/main.c', '    (void)app; (void)event; (void)user;\n',
          '    (void)user;\n    if (strcmp(event->name, "/project/moved")) return;\n'
          '    if (strstr(event->payload, "\\"to\\":\\"boats\\"") && (argand_app_set(app, "wind", "7") || argand_app_raise(app, "/app/order-in", 1, NULL))) abort();\n'
          '    if (strstr(event->payload, "\\"to\\":\\"order\\"") && argand_app_go(app, "overview")) abort();\n'),
    'rust': ('rust/src/main.rs', '    let _ = (app, event);\n',
             '    if event.name == "/project/moved" && event.payload.contains("\\"to\\":\\"boats\\"") {\n        app.set("wind", 7)?;\n        app.raise("/app/order-in", 1.0, None)?;\n'
             '    } else if event.name == "/project/moved" && event.payload.contains("\\"to\\":\\"order\\"") {\n        app.go("overview")?;\n    }\n'),
    'go': ('go/main.go', 'func onEvent(app *App, event Event) {}\n',
           'func onEvent(app *App, event Event) {\n\tvar err error\n\tswitch event.Name + event.Payload {\n\tcase `/project/moved{"from":"overview","to":"boats"}`:\n'
           '\t\tif err = app.Set("wind", 7); err == nil {\n\t\t\terr = app.Raise("/app/order-in", 1, nil)\n\t\t}\n'
           '\tcase `/project/moved{"from":"boats","to":"order"}`:\n\t\terr = app.Go("overview")\n\t}\n\tif err != nil {\n\t\tpanic(err)\n\t}\n}\n'),
    'python': ('python/main.py', 'def on_event(app, event):\n    pass\n',
               'def on_event(app, event):\n    if event.name == "/project/moved" and event.payload["to"] == "boats":\n        app.set("wind", 7)\n        app.raise_event("/app/order-in", 1)\n'
               '    elif event.name == "/project/moved" and event.payload["to"] == "order":\n        app.go("overview")\n'),
    'typescript': ('typescript/main.ts', '  void app;\n  void event;\n',
                   '  if (event.name !== "/project/moved") return;\n  const { to } = event.payload as { to: string };\n'
                   '  if (to === "boats") {\n    app.set("wind", 7);\n    app.raise("/app/order-in", 1);\n  } else if (to === "order") app.go("overview");\n'),
}
HOOK_EVENTS = ['at 100 key b', 'at 1900 dump back.cells']


def several_language(work, source, language):
    """A project of several screens as a program, with its runtime beside it and as one file: with the same events file
    it writes the frames that Argand Stage writes, in the middle of a move and of a part that comes too."""
    root = os.path.abspath(os.path.join(source, '..', '..', '..'))
    expect(PREFIX, 'run.py needs --prefix (the installed SDK) for the export tests')
    desk = desk_made(work)
    wanted = desk_wanted(work, desk)
    target = os.path.join(work, 'export')
    studio(work, [desk, '--export', target], 'export')
    command, env = BUILDERS[language](root, target, dict(ENV))
    env = env or ENV
    events = os.path.join(work, 'day.events')

    def run(folder, *args, code=0):
        os.makedirs(folder, exist_ok=True)
        done = subprocess.run(command + list(args), cwd=folder, env=env, capture_output=True, text=True, timeout=patient(900))
        expect(done.returncode == code, f'the {language} program with {" ".join(args)}: {done.returncode}, not {code}\n{done.stdout[-2000:]}{done.stderr[-2000:]}')
        return done
    ran = os.path.join(work, 'ran')
    run(ran, '--events', events)
    frames_same(desk_frames(ran), wanted, f'the {language} program')
    # Its own length and frame rate, and a last frame, as a program of one screen has them.
    run(ran, '--events', events, '--seconds', '1.4', '--fps', '30', '--dump', 'end.cells')
    studio(work, [desk, '--events', events, '--scene-seconds', '1.4', '--scene-fps', '30', '--scene-dump', 'end.cells'], 'the first 1.4 s')
    with open(os.path.join(work, 'end.cells')) as a, open(os.path.join(ran, 'end.cells')) as b:
        expect(a.read() == b.read(), f'the {language} program: its last frame at 1.4 s is not Argand Stage\'s')
    # A line that cannot be read, and a file that is not there, are refused before anything is played.
    with open(os.path.join(work, 'wrong.events'), 'w') as f:
        f.write('at 100 key b\nat 200 fly away\n')
    said = run(os.path.join(work, 'refused'), '--events', os.path.join(work, 'wrong.events'), '--dump', 'no.cells', code=1).stderr
    expect('2' in said and 'fly' in said, f'the {language} program does not say which line it refuses: {said}')
    run(os.path.join(work, 'refused'), '--events', 'nowhere.events', '--dump', 'no.cells', code=1)
    run(os.path.join(work, 'refused'), '--fps', '0', '--dump', 'no.cells', code=2)
    expect(not os.path.exists(os.path.join(work, 'refused', 'no.cells')), f'the {language} program wrote a frame of a run it refused')
    # What its own work does: from the same key it comes back by itself, a second before the project alone would, with another wind.
    file, empty, written = HOOK[language]
    with open(os.path.join(target, *file.split('/'))) as f:
        text = f.read()
    expect(text.count(empty) == 1, f'{file} has no empty place for the work of the program')
    with open(os.path.join(target, *file.split('/')), 'w') as f:
        f.write(text.replace(empty, written))
    command, env = BUILDERS[language](root, target, dict(ENV))
    env = env or ENV
    with open(os.path.join(work, 'hook.events'), 'w') as f:
        f.write('\n'.join(HOOK_EVENTS) + '\n')
    run(os.path.join(work, 'hook'), '--events', os.path.join(work, 'hook.events'))
    with open(os.path.join(work, 'hook', 'back.cells')) as f:
        back = dump_rows(f.read().splitlines())
    expect('HARBOUR' in back and '7.0' in back, f'the {language} program: set, raise and go in on_event did not do their work:\n{back}')
    # Values that are made up: the same as Argand Stage's, with a word in the end; and refused where there is nothing to make up.
    said = run(os.path.join(work, 'refused'), '--mock', '--dump', 'no.cells', code=2).stderr
    expect('nothing to make up' in said, f'the {language} program does not say why it shows no mock data: {said}')
    made, target = mock_made(work), os.path.join(work, 'mock-export')
    asked = (['--seed', '7'], ['--case', 'huge'], ['--case', 'missing', '--seed', '3'])
    frames = [mock_wanted(work, made, *args) for args in asked]
    studio(work, [made, '--export', target], 'export')
    command, env = BUILDERS[language](root, target, dict(ENV))
    env = env or ENV
    for args, want in zip(asked, frames):
        folder = os.path.join(work, 'ran-' + '-'.join(args))
        said = run(folder, *args, '--events', os.path.join(work, 'mock.events')).stderr
        frames_same(mock_frames(folder), want, f'the {language} program with {" ".join(args)}')
        expect(MOCK_WORDS in said, f'the {language} program does not say that it was mock data: {said}')
    expect(MOCK_WORDS not in run(os.path.join(work, 'live'), '--seconds', '0.1', '--dump', 'live.cells').stderr, f'the {language} program calls its own values mock data')
    for args in (['--seed', '0'], ['--seed', '4294967296'], ['--seed', 'x'], ['--case', 'none']):
        run(os.path.join(work, 'refused'), *args, '--dump', 'no.cells', code=2)
    expect(not os.path.exists(os.path.join(work, 'refused', 'no.cells')), f'the {language} program wrote a frame of a run it refused')
    print(f'  the {language} program writes {len(wanted)} frames as Argand Stage does, 5 of them halfway, and its own work sets, raises and goes; {4 * len(asked)} more with mock data')


# ---- values that are made up (ARGAND-3-PROJECTS.md, 11) ------

CASES = ['everyday', 'empty', 'one', 'long', 'wide', 'missing', 'late', 'huge', 'below-zero', 'error', 'burst']
MOCK_WORDS = 'that was mock data'


def plain_part(ident, op, x, y, width, height, fields, **more):
    return dict({'id': ident, 'op': op, 'name': ident, 'x': x, 'y': y, 'width': width, 'height': height, 'fields': fields, 'activation': []}, **more)


def shared_words(field):
    return {'expression': {'path': '/shared/' + field}}


def mock_made(work, name='made', on=None):
    """The desk, where the wind and a new note of the program say how they are made up."""
    desk = json.loads(json.dumps(DESK))
    desk['shared'][0]['mock'] = {'how': 'waves', 'wild': 0.9}
    desk['shared'].append({'id': 'note', 'name': 'Note', 'kind': 'text', 'longest': 60, 'first': 'none', 'by': 'program', 'mock': {'how': 'wanders'}})
    desk['screens'][0]['elements'].append(plain_part('note', 'label', 1, 7, 20, 1, {'text': shared_words('note')}))
    if on is not None:
        desk['mock'] = on
    path = os.path.join(work, name + '.argand.json')
    with open(path, 'w') as f:
        json.dump(desk, f)
    return path


MOCK_EVENTS = ['at 100 dump mock-a.cells', 'at 200 set wind 41.5', 'at 2300 dump mock-b.cells', 'at 2400 key b', 'at 2600 dump mock-c.cells', 'at 4000 dump mock-d.cells']


def mock_frames(folder):
    out = {}
    for name in 'abcd':
        with open(os.path.join(folder, f'mock-{name}.cells')) as f:
            out[name] = f.read()
    return out


def mock_wanted(work, path, *args):
    """Argand Stage's own frames with mock data."""
    folder = os.path.join(work, 'mock-' + '-'.join(args).replace('--', ''))
    os.makedirs(folder)
    events = os.path.join(work, 'mock.events')
    with open(events, 'w') as f:
        f.write('\n'.join(MOCK_EVENTS) + '\n')
    studio(folder, [path, *args, '--events', events], ' '.join(args))
    return mock_frames(folder)


DATA_STEPS = [
    'wait 300', 'key d', 'wait 300', 'dump sheet.cells', 'key x', 'wait 200', 'dump nothing.cells',
    # In a small window the last lines are below the edge.
    'wheel 70 18 6', 'wait 200', 'click-on not made up', 'wait 200', 'text in waves', 'key enter', 'wait 300', 'dump how.cells', 'key x', 'wait 400', 'dump on.cells',
    'key escape', 'wait 400', 'dump stage.cells', 'wait 1500', 'dump stage-later.cells', 'click-on MOCK DATA', 'wait 300', 'dump again.cells',
    'click-on 2030', 'wait 100', 'key a ctrl', 'text 0', 'key enter', 'wait 200', 'dump seed-0.cells',
    'key t', 'wait 200', 'key t', 'wait 200', 'dump one.cells', 'click-on All cases side by side', 'wait 1200', 'dump all.cells', 'key escape', 'wait 300', 'dump back.cells',
    'key escape', 'wait 300', 'key e ctrl', 'wait 400', 'dump asked.cells', 'key escape', 'wait 300', 'dump not.cells',
    'key e ctrl', 'wait 300', 'key l', 'wait 1500', 'dump out.cells', 'key e ctrl', 'wait 300', 'key i', 'wait 300', 'dump beside.cells', 'key enter', 'wait 1500', 'dump in.cells',
    'key s ctrl', 'wait 400', 'key enter', 'wait 400', 'key d', 'wait 300', 'key x', 'wait 300', 'key escape', 'wait 300', 'dump off.cells']


def mock_data(work, source):
    """The sheet with the data of a project, by hand at three sizes; the switch and its words; the question at the export with
    its three answers; and the same on the command line, with what is refused."""
    for size_ in ('160x48', '120x36', '80x24'):
        place = os.path.join(work, size_)
        os.makedirs(place)
        desk = desk_made(place)
        with open(os.path.join(place, 'data.script'), 'w') as f:
            f.write('\n'.join(DATA_STEPS) + '\n')
        studio(place, ['--size', size_, '--script', 'data.script', desk], f'the data at {size_}')
        at = lambda name: screen(cells(os.path.join(place, name + '.cells')))

        def shows(name, *words):
            for word in words:
                expect(word in at(name), f'{size_}, {name}: "{word}" is not on the screen:\n{at(name)}')
        shows('sheet', 'mock data', 'Wind', 'Chosen boat', 'Storm', '2030', 'Made up by the screens themselves: tide on Overview (walk)')
        expect('MOCK DATA' not in at('sheet') + at('nothing') and 'Nothing here is made up yet' in at('nothing'), f'{size_}: the switch turns where nothing is made up:\n{at("nothing")}')
        shows('how', 'in waves')
        # The notice takes two lines in a small window, and the sheet lies over all but the last one: both are to be read.
        shows('on', 'Mock data is on', 'before 3.0', 'cannot open.')
        for name in ('on', 'stage', 'stage-later', 'again', 'one', 'all', 'back'):
            shows(name, 'MOCK DATA')
        expect(at('stage') != at('stage-later'), f'{size_}: the wind stands still')
        shows('seed-0', 'whole number from 1')
        shows('back', 'All cases side by side')
        shows('asked', 'W I T H   M O C K   D A T A', 'Wind', 'leave it out', 'include it', 'do not export')
        shows('not', 'Nothing was exported')
        shows('beside', 'E X P O R T', 'is already there')
        expect('MOCK DATA' not in at('off'), f'{size_}: the bar still says mock data:\n{at("off")}')
        with open(desk) as f:
            saved = json.load(f)
        expect(saved['mock'].get('on') is True and saved['mock'].get('case') == 'one' and saved['shared'][0]['mock'] == {'how': 'waves'}, f'{size_}: saved: {saved.get("mock")}, {saved["shared"][0]}')
        kept = []
        for folder in ('desk-export', 'desk-export-2'):
            with open(os.path.join(place, folder, 'python', 'main.py')) as f:
                kept.append(f.read())
        expect('MOCK DATA' not in kept[0] and 'MOCK DATA' in kept[1] and 'Wind' in kept[1].split('import sys')[0], f'{size_}: the programs do not say what is made up:\n{kept[1][:900]}')
    print('  the data of a project at three sizes: the switch, its words, a seed, the cases, and the export with it and without')
    # The command line: the same values each time, others for another seed, every case drawn, and what is refused.
    made = mock_made(work)
    first = mock_wanted(work, made, '--mock')
    expect(first == mock_wanted(work, made, '--seed', '2030'), 'the seed that everybody has is not 2030')
    other = mock_wanted(work, made, '--seed', '7')
    expect(first['a'] != other['a'] and first['a'] != first['b'], 'another seed or another time shows the same values')
    rows = dump_rows(first['b'].splitlines())
    expect('41.5' not in rows, f'what the program sets comes through the mock data:\n{rows}')
    drawn = {case: mock_wanted(work, made, '--case', case) for case in CASES}
    expect(drawn['everyday'] == first and len({json.dumps(d) for d in drawn.values()}) >= 8, 'the cases look alike')
    for name, args, words in (
            ('desk', ['--mock'], 'nothing to make up'), ('made', ['--case', 'none'], 'everyday'), ('made', ['--seed', '0'], '4294967295'), ('made', ['--seed', '4294967296'], '4294967295'),
            ('made', ['--seed', 'x'], '4294967295'), ('made', ['--case'], '')):
        path = desk_made(work) if name == 'desk' else made
        said = studio(work, [path, *args, '--events', os.path.join(work, 'mock.events')] if len(args) > 1 or name == 'desk' else [path, *args], ' '.join(args), expect_ok=False)
        expect(said.returncode and words in said.stderr, f'{args} on {name} is not refused with a reason: {said.returncode} {said.stderr}')
    # An export writes it only where it was asked for, and says which.
    for args, on in (([], False), (['--mock'], True), (['--case', 'huge'], True)):
        out = os.path.join(work, 'out-' + str(len(args)) + str(on))
        said = studio(work, [mock_made(work, 'kept', {'on': True}), *args, '--export', out], 'export').stdout
        with open(os.path.join(out, 'project.json')) as f:
            expect(json.load(f)['mock']['on'] is on, f'export {args}: mock data is not {on}')
        expect(('start with mock data' if on else 'without the mock data') in said, f'export {args} does not say it: {said}')
        shutil.rmtree(out)
    print(f'  on the command line: {len(CASES)} cases, two seeds, the same each time, and six refusals')


def several_screens(work, source):
    """What Argand Stage writes of a project of several screens: the same bytes each time, and a program of it, or its
    document changed by hand, opens again."""
    desk = desk_made(work)
    wanted = desk_wanted(work, desk)
    print(f'  {len(wanted)} frames of a day at the harbour')
    out = os.path.join(work, 'export')
    studio(work, [desk, '--export', out], 'export')
    with open(desk) as f:
        made = json.load(f)
    before = json.loads(studio(work, ['--check-saved', desk], 'saved').stdout)
    programs = {'c/main.c': 'c', 'rust/src/main.rs': 'rust', 'go/main.go': 'go', 'python/main.py': 'python', 'typescript/main.ts': 'typescript'}
    programs.update({f'single/{f}': f.rsplit('.', 1)[1] for f in os.listdir(os.path.join(out, 'single'))})
    expect(len(programs) == 10, f'the programs: {list(programs)}')
    for file, language in programs.items():
        path = os.path.join(out, *file.split('/'))
        saved = os.path.join(work, 'again.argand.json')
        if os.path.exists(saved):
            os.unlink(saved)
        studio(work, ['--import', path, '--export', os.path.join(work, 'again')], f'{file}: opened again')
        with open(os.path.join(work, 'again', 'project.json')) as f:
            again = json.load(f)
        expect([s['id'] for s in again['screens']] == [s['id'] for s in made['screens']] and again['moves'] == before['moves'] and again['shared'] == before['shared'],
               f'{file} opens as another project: {json.dumps(again)[:900]}')
        shutil.rmtree(os.path.join(work, 'again'))
        with open(path) as f:
            text = f.read()
        # Its document changed by hand: the project opens as it was made, and the report says that the change is not in it.
        changed = os.path.join(work, 'changed.' + path.rsplit('.', 1)[1])
        expect(text.count('Skua') >= 1, f'{file} does not hold the names of the boats')
        with open(changed, 'w') as f:
            f.write(text.replace('Skua', 'Coot'))
        said = studio(work, ['--import', changed, '--export', os.path.join(work, 'again')], f'{file}, changed')
        expect('changed' in said.stdout, f'{file}: nothing says that the document was changed:\n{said.stdout}')
        shutil.rmtree(os.path.join(work, 'again'))
        # Without the project it carries, it is refused with the way that works.
        bare = os.path.join(work, 'bare.' + path.rsplit('.', 1)[1])
        with open(bare, 'w') as f:
            f.write(text.replace('argand-project-base64', 'something-else'))
        said = studio(work, ['--import', bare, '--export', os.path.join(work, 'none')], f'{file}, without its project', expect_ok=False)
        expect(said.returncode and 'project.json' in said.stdout + said.stderr, f'{file} without its project: {said.returncode} {said.stdout}{said.stderr}')
    print(f'  {len(programs)} programs open again as the project, say so when their document was changed, and are refused without the project')


def move_by_mouse(work, source):
    """The map of the moves stands with what is in the chosen move beside it. A press on something in the move gives it the
    keys: what is typed then is about the move, and not about the list of moves above it."""
    desk = desk_made(work)
    with open(os.path.join(work, 'move.script'), 'w') as f:
        f.write('\n'.join(['wait 300', 'click-on SCREENS', 'wait 200', 'key s', 'wait 500', 'click-on @dx=16 Transition', 'wait 200', 'dump list.cells', 'text scroll-up', 'wait 100', 'key enter',
                           'wait 300', 'dump chosen.cells', 'key s ctrl', 'wait 400', 'key enter', 'wait 300']) + '\n')
    studio(work, ['--size', '170x50', '--script', 'move.script', desk], 'the look of a move, by mouse and keys')
    with open(desk) as f:
        moves = json.load(f)['moves']
    expect([m['transition']['name'] for m in moves] == ['scroll-up', 'lamp-genie', 'scroll-up'],
           f'typing did not choose the look of the move: {[m["transition"] for m in moves]}\n{screen(cells(os.path.join(work, "chosen.cells")))}')
    print('  a press on the look of a move and a word: the move comes with that look')


def readme_rate(work, source):
    """The README of an export says how many frames a second the programs beside it play, and that Argand Stage writes the
    same file with the command it gives: the rate is the programs' own, and the command names it."""
    out = os.path.join(work, 'export')
    studio(work, ['--sample', 'operations', '--export', out], 'export')
    with open(os.path.join(out, 'README.md')) as f:
        readme = f.read()
    said = re.search(r'\((\d+) by default\)', readme)
    expect(said, 'the README does not say how many frames a second are usual')
    for file in ('c/argand_app.h', 'rust/src/argand_app.rs', 'go/argand_app.go', 'python/argand_app.py', 'typescript/argand_app.ts'):
        with open(os.path.join(out, *file.split('/'))) as f:
            rates = {int(float(n)) for n in re.findall(r'(?:fps = |fps(?:, mut dump)?\) = \(None, |"fps", |"--fps", type=float, default=)([1-9][0-9.]*)', f.read())}
        expect(rates == {int(said[1])}, f'{file} plays {rates} frames a second, and the README says {said[1]}')
    expect(f'--scene-fps {said[1]}' in readme, 'the command for Argand Stage in the README leaves the rate out, and its own is another')


DIRECT = {'readme_rate': readme_rate, 'move_by_mouse': move_by_mouse, 'project_screens': project_screens, 'first_run': first_run, 'screens_when': screens_when, 'several_screens': several_screens, 'mock_data': mock_data, 'import_roundtrip': import_roundtrip, 'import_sources': import_sources, 'import_terminal': import_terminal,
          'import_sharing': import_sharing, 'export_hostile': export_hostile, 'import_carried': import_carried,
          'project_checks': project_checks, 'library_names': library_names,
          'import_scale': import_scale, 'project_members': project_members, 'import_saves': import_saves, 'screen_bounds': screen_bounds, 'export_names': export_names, 'python_runtime': python_runtime, 'typed_once': typed_once, 'copying': copying, 'project_ops': project_ops,
          'project_mutants': project_mutants, 'submission': submission}


def check_starters(work, out):
    expect('0 of ' in out and 'starters failed' in out, out)
    expect('0 element kinds are not under BUILD' in out, out)


def check_board(work, out):
    def shot(name):
        return screen(cells(os.path.join(work, f'board-{name}.cells')))

    def saved(name):
        for root, _, files in os.walk(work):
            for f in files:
                if f.lower().startswith(name) and f.endswith('.argand.json'):
                    with open(os.path.join(root, f)) as held:
                        return json.load(held)
        raise AssertionError(f'{name} was not saved')

    expect('other looks' not in shot('soon'), 'the examples come before the pointer has rested on the row')
    # The shelf's first row is the Label component: its first look as it is, its other looks from the list, then the same
    # label drawn other ways (in other colours among them), a dozen and more in all.
    label = shot('label')
    with open(os.path.join(HERE, '..', '..', '..', 'packs', 'components.json')) as f:
        looks = next(c for c in json.load(f)['components'] if c['name'] == 'Label')['looks']
    listed = sum(look['name'][:18] in label for look in looks[1:])
    expect('One line of text' in label and 'as it is' in label and listed >= 8 and 'words in red' in label and listed + label.count('A quiet line') - 1 >= 12,
           f'the Label component is not shown in its looks and a dozen more: {listed} of its looks, {label.count("A quiet line") - 1} other ways')
    expect('other looks' not in shot('placed') and 'Label, words in red placed' in shot('placed') or 'in red placed' in shot('placed'), 'the press on a look did not place it')
    expect('Simulated snow' in shot('snow') and 'Pearl bloom' in shot('snow'), 'the snow globe is not shown with other weather')
    listed = shot('list')
    for words in ('PLACED 4', 'A quiet line', 'Snow globe', 'Smooth gauge, ', 'Rule', 'Layer view'):
        expect(words in listed, f'the tab of what is placed does not show "{words}"')
    expect('layerview1' in shot('chosen') and 'PLACED 4' in shot('chosen') and 'Simulated' not in shot('chosen'), 'the first press in the list does not show the piece')
    expect('layerview1' in shot('details') and 'GEOMETRY' in unspaced(shot('details')).upper() or 'rename' in shot('details'), 'the second press does not turn to the details')
    expect('One line of text' in shot('open') and 'One line of text' not in shot('left'), 'the examples stay when the pointer has left them')
    expect(shot('pack').count('CPU %') >= 5, 'the metric tile is not shown in other looks')
    doc = saved('untitled')
    names = {e['id']: e['name'] for e in doc['elements']}
    expect(names.get('layerview1') == 'Snow globe' and len(names) == 4, f'the pieces do not keep what they were placed as: {names}')
    red = next(e for e in doc['elements'] if e['op'] == 'label')
    expect(red['fields']['foreground'] == '#f0434f', f'the label was not placed in the look pressed: {red["fields"]}')
    expect('as it is' in shot('orrery') and 'vertices' in shot('orrery'), 'Fashionably Late does not run in the samples')
    look = re.search(r'drawn with (\S+)', shot('look'))
    expect(look and 'Velvet Circuitry' in shot('look'), 'Fashionably Late is not shown drawn another way, and in other colours')
    expect(saved('fashionably-late').get('glyphs') == look.group(1), f'Fashionably Late was not opened in the look pressed, {look.group(1)}')
    # A screen drawn and coloured otherwise keeps it in its file, in its program, and through the import of that program
    # without the project it carries; what is no glyph style or palette of the SDK is refused.
    doc = saved('untitled')
    doc.update(glyphs='braille', colors='tidal')
    kept = os.path.join(work, 'kept.argand.json')
    with open(kept, 'w') as f:
        json.dump(doc, f)
    studio(work, [kept, '--export', os.path.join(work, 'program')], 'look-export')
    with open(os.path.join(work, 'program', 'python', 'main.py')) as f:
        program = f.read()
    expect('\\"op\\":\\"look\\",\\"glyphs\\":\\"braille\\"' in program.replace('"\n    "', '') and 'tidal' in program, 'the program does not say how the screen is shown')
    bare = os.path.join(work, 'bare.py')
    with open(bare, 'w') as f:
        f.write(re.split(r'\n# Argand Stage project this program was made from', program)[0] + '\n')
    studio(work, ['--import', bare, '--export', os.path.join(work, 'again')], 'look-import')
    with open(os.path.join(work, 'again', 'project.json')) as f:
        again = json.load(f)
    expect((again.get('glyphs'), again.get('colors'), again['story']) == ('braille', 'tidal', doc['story']), f'the import lost how the screen is shown: {again.get("glyphs")}, {again.get("colors")}, {again["story"]}')
    for member, wrong in (('glyphs', 'crayon'), ('colors', 'nowhere')):
        with open(kept, 'w') as f:
            json.dump({**doc, member: wrong}, f)
        run = studio(work, [kept, '--export', os.path.join(work, 'refused')], 'a wrong look', expect_ok=False)
        expect(run.returncode != 0 and wrong in run.stdout + run.stderr, f'a screen with {member} {wrong} was taken: {run.stdout}{run.stderr}')


def check_looks(work, out):
    """Whatever can be placed shows itself in an example, and has the same in other looks to choose from."""
    print('  ' + out.strip().replace('\n', '\n  '))
    expect(re.search(r'^0 of [1-9]\d\d things to place are without examples$', out, re.M), 'something to place has no example, or no other look')


CHECKS = {name[6:]: f for name, f in globals().items() if name.startswith('check_')}
SCRIPTS = {name[7:]: f for name, f in globals().items() if name.startswith('script_')}
PREPARES = {name[8:]: f for name, f in globals().items() if name.startswith('prepare_')}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--studio', required=True)
    parser.add_argument('--source', default=HERE)
    parser.add_argument('--test', required=True)
    parser.add_argument('--work')
    parser.add_argument('--keep', action='store_true')
    parser.add_argument('--prefix', help='the installed SDK, for building exports')
    parser.add_argument('--play', help='argand-play, for the documentation\'s programs')
    parser.add_argument('--sanitized', action='store_true', help='Argand Stage is built with the sanitizers')
    a = parser.parse_args()
    studio = os.path.abspath(a.studio)
    source = os.path.abspath(a.source)
    work = a.work or tempfile.mkdtemp(prefix=f'studio-{a.test}-')
    os.makedirs(work, exist_ok=True)
    script = os.path.join(source, a.test + '.script')
    if a.test in SCRIPTS:
        script = os.path.join(work, a.test + '.script')
        with open(script, 'w') as f:
            f.write(SCRIPTS[a.test](source))
    size_arg, extra = '170x50', []
    with open(script) if os.path.exists(script) else open(os.devnull) as f:
        for line in f:
            if line.startswith('# size '):
                size_arg = line.split()[2]
            elif line.startswith('# args '):
                extra += line.split()[2:]
    env = dict(os.environ, HOME=os.path.join(work, 'home'), XDG_DATA_HOME=os.path.join(work, 'data'))
    global STUDIO, ENV, PREFIX, PLAY, SANITIZED
    STUDIO, ENV, PREFIX, PLAY, SANITIZED = studio, env, a.prefix, a.play and os.path.abspath(a.play), a.sanitized
    for d in ('home', 'data'):
        os.makedirs(os.path.join(work, d), exist_ok=True)
    if a.test in PREPARES:
        PREPARES[a.test](work)
    if a.test in DIRECT:
        try:
            DIRECT[a.test](work, source)
        except (Failure, subprocess.TimeoutExpired) as failure:
            print(f'{a.test}: FAILED: {failure}\n(work directory {work})')
            return 1
        except Skipped as skipped:
            print(f'{a.test}: SKIPPED, not passed: {skipped}')
            return SKIP
        print(f'{a.test}: ok')
        if not a.keep and not a.work:
            shutil.rmtree(work, ignore_errors=True)
        return 0
    if a.test.startswith(('export_', 'single_', 'page_', 'several_')):
        language = a.test.split('_', 1)[1]
        try:
            expect(language in BUILDERS, f'no language {language}')
            {'export': export_language, 'single': single_language, 'page': page_language, 'several': several_language}[a.test.split('_')[0]](work, source, language)
        except Skipped as skipped:
            print(f'{a.test}: SKIPPED, not passed: {skipped}')
            return SKIP
        except (Failure, subprocess.TimeoutExpired) as failure:
            print(f'{a.test}: FAILED: {failure}\n(work directory {work})')
            return 1
        print(f'{a.test}: ok')
        if not a.keep and not a.work:
            shutil.rmtree(work, ignore_errors=True)
        return 0
    command = [studio, '--size', size_arg, '--script', script] + extra
    if a.test in ('starters', 'fields', 'readable', 'packs', 'looks'):
        command = [studio, {'starters': '--starters', 'fields': '--check-fields', 'readable': '--check-layout', 'packs': '--check-packs', 'looks': '--check-looks'}[a.test]]
    elif a.test == 'published':
        command = [studio, '--check-open', os.path.join(source, 'fixtures', 'published-every-kind.argand.json')]
    elif a.test == 'choices':
        # Fonts for the lettering resources: the TheDraw font of the scene examples, and the outline font of the Go tests.
        root = os.path.join(source, '..', '..', '..')
        with open(os.path.join(root, 'examples', 'scene-json', 'scenes', 'tdf-text.json')) as f:
            font = next(s['base64'] for s in json.load(f)['steps'] if s['op'] == 'tdf-font')
        import base64
        with open(os.path.join(work, 'lab.tdf'), 'wb') as f:
            f.write(base64.b64decode(font))
        command = [studio, '--check-choices', os.path.join(work, 'lab.tdf'), os.path.join(root, 'bindings', 'go', 'testdata', 'square.otf')]
    elif a.test == 'examples':
        command = [studio, '--check-examples', os.path.join(work, 'exports')]
    elif a.test == 'gallery_values':
        # A value defined, then set as the Gallery's widget documents do, coloured into the whole screen.
        command = [studio, '--check-gallery', gallery_values(work, 'values', [
            ('values-open', [{'op': 'define', 'path': '/fill', 'value': '#11171e'}] + screen_of({'expression': {'path': '/fill'}})
             + [[{'op': 'set', 'path': '/fill', 'value': '#263837'}]])])]
    elif a.test == 'samples':
        command = [studio, '--sample', 'operations', '--export', os.path.join(work, 'warmup')]
    # Instrumented Argand Stage builds take longer to draw the complete scripted sessions.
    timeout = int(os.environ.get('ARGAND_STUDIO_TEST_SCRIPT_TIMEOUT', '600'))
    # Two checks go through everything there is: every_kind places each starter, typing it into the shelf's filter,
    # and choices tries every choice. On a quiet runner they took 520 and 340 seconds, and up to 600 and 550 with
    # another run beside them, so 600 left every_kind nothing to spare. They have twice that.
    if a.test in ('every_kind', 'choices'):
        timeout = max(timeout, 1200)
    run = subprocess.run(command, cwd=work, env=env, capture_output=True, text=True, timeout=patient(timeout))
    out = run.stdout + run.stderr
    try:
        expect(run.returncode == 0, f'Argand Stage exited with {run.returncode}:\n{out}')
        CHECKS[a.test](work, out)
    except Failure as failure:
        print(f'{a.test}: FAILED: {failure}\n(work directory {work})')
        return 1
    print(f'{a.test}: ok')
    if not a.keep and not a.work:
        shutil.rmtree(work, ignore_errors=True)
    return 0


if __name__ == '__main__':
    sys.exit(main())

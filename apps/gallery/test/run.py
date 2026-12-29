#!/usr/bin/env python3
"""Drive one Gallery exhibit with a scripted session and check the screen.

    run.py --gallery BIN --source DIR --test NAME [--work DIR] [--keep]

A test is DIR/NAME.script (the kit's --script steps: wait, key, text,
click, drag, wheel, dump). Its first lines say `# exhibit ID` and may say
`# size CxR`, and `# hall` to start in the hall in front of the exhibit
rather than inside it. The Gallery opens at the exhibit, steps inside (the piece is
the whole window, so script coordinates are the exhibit's cells) and runs
the script in a fresh directory with ARGAND_KIT_TRACE set; then the check named
NAME below reads the dumps and fails with a reason. Any command the
exhibit's scene refused fails every test.

The test `hang` opens every exhibit in ORDER at the smallest, a middle and
the largest size an exhibit must lay out at and fails on any refusal.
"""
import argparse
import json
import os
import re
import shutil
import stat
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
# The Gallery under test is built against an SDK with the sanitizers (--sanitized), which slow every access: an
# exhibit's session that takes 343 seconds plainly took 496 and then 728 seconds with them on the same runner.
SANITIZED = 1


def patient(seconds):
    """A time limit chosen for a free machine, stretched by how overcommitted this one is now: load over
    processors, at least 1 and at most 10 (the same rule as tools/gallery/chrome.mjs). On a runner with 142
    ready to run on 32 processors, Argand Stage's check of every choice ran past its 600 seconds with nothing
    wrong in it. Limits only, never a measurement. Where the load cannot be read, the limit is as written. A
    sanitized Gallery has three times as long."""
    try:
        return seconds * SANITIZED * min(max(os.getloadavg()[0] / (os.cpu_count() or 1), 1), 10)
    except (AttributeError, OSError):
        return seconds * SANITIZED


class Failure(Exception):
    pass


def expect(condition, message):
    if not condition:
        raise Failure(message)


# ---- reading a dump ----------------------------------------------------------

def cells(path):
    """A dump as {(x, y): (scalar, fg, bg)}."""
    expect(os.path.exists(path), f'{os.path.basename(path)} was not written')
    out = {}
    with open(path) as f:
        for line in f:
            p = line.split()
            if len(p) >= 5:
                out[(int(p[0]), int(p[1]))] = (int(p[2]), int(p[3]), int(p[4]))
    return out


def size(grid):
    return (max(x for x, _ in grid) + 1, max(y for _, y in grid) + 1)


def row(grid, y, x0=0, x1=None):
    w, _ = size(grid)
    x1 = w if x1 is None else x1
    return ''.join(chr(c) if c >= 32 else ' ' for c in (grid.get((x, y), (32,))[0] for x in range(x0, x1)))


def screen(grid):
    _, h = size(grid)
    return '\n'.join(row(grid, y) for y in range(h))


def find(grid, needle):
    """(x, y) of the first row holding needle, or None."""
    _, h = size(grid)
    for y in range(h):
        x = row(grid, y).find(needle)
        if x >= 0:
            return (x, y)
    return None


def changed(a, b, x0, y0, x1, y1):
    """Cells of the rectangle whose glyph or colours differ between two dumps."""
    return sum(1 for y in range(y0, y1) for x in range(x0, x1) if a.get((x, y)) != b.get((x, y)))


def dump(work, name):
    return cells(os.path.join(work, name + '.cells'))


# ---- the checks --------------------------------------------------------------

def check_typed_once(work, out):
    shown = dump(work, 'typed_once')
    expect(find(shown, 'zq jx wvk'), 'what was typed is not on the page as it was typed:\n' + screen(shown))


def check_prompts(work, out):
    first = dump(work, 'prompts-0')
    expect(find(first, 'black-creme') and find(first, '01 / 16'), 'the room did not open at the first material, 01 / 16')
    expect(find(first, '"look": "black-creme"'), 'the scene command for the material is not on screen')
    typed = dump(work, 'prompts-1')
    expect(find(typed, 'type here hello argand'), 'typing did not reach the prompt:\n' + screen(typed))
    turned = dump(work, 'prompts-2')
    expect(find(turned, '02 / 16') and find(turned, '"look": "lavender-hush"'), 'page down did not change the material')
    expect(find(turned, 'braille'), 'the record does not show lavender-hush\'s braille stars')
    expect(find(turned, 'hello argand'), 'the typed text did not survive a change of material')
    expect(changed(typed, turned, 30, 5, 110, 30) > 200, 'the stage did not redraw for the new material')
    clicked = dump(work, 'prompts-3')
    expect(find(clicked, '09 / 16') and find(clicked, '"look": "nebula"'), 'clicking nebula in the list did not choose it')
    expect(find(clicked, 'plasma'), 'the record does not show nebula\'s plasma')
    walked = dump(work, 'prompts-4')
    expect(find(walked, '10 / 16') and find(walked, 'CHROMATIC TYPE'), 'down in the focused list did not move to chromatic-type')
    shown = dump(work, 'prompts-5')
    expect(find(shown, '"layout": "prompt"'), 'a field-only material is not shown with its input row and the option that gives it')
    expect(find(shown, 'hello argand!'), 'tab did not return the focus to the prompt for typing')
    long = dump(work, 'prompts-6')
    expect(find(long, 'tail end of a long line.'), 'after a long run of typing the prompt stopped taking input:\n' + screen(long))


def check_oblique(work, out):
    first = dump(work, 'oblique-0')
    expect(find(first, 'O B L I Q U E') and find(first, 'THE SKY'), 'the sky opened without its title or its panel')
    expect(find(first, 'heading 30\u00b0  slant 26\u00b0'), 'the readout does not show the stock heading and slant')
    expect(find(first, '\u276f heading'), 'no mark shows that heading is the chosen setting:\n' + screen(first))
    dots = lambda scalar: 0x2801 <= scalar <= 0x28ff        # a star's light, dot by dot
    stars = sum(1 for (scalar, _, _) in first.values() if dots(scalar))
    hazy = sum(1 for (scalar, fg, bg) in first.values() if (0x2580 <= scalar < 0x25a0 or 0x1fb00 <= scalar < 0x1fb70) and fg != bg)
    expect(stars > 30, f'only {stars} stars in the sky')
    expect(hazy > 500, f'only {hazy} cells of haze')
    turned = dump(work, 'oblique-1')
    expect(find(turned, 'heading 40\u00b0'), 'right twice did not turn the heading by 10 degrees')
    expect(changed(first, turned, 0, 3, 60, 30) > 100, 'the sky did not change with the heading')
    slanted = dump(work, 'oblique-2')
    expect(find(slanted, 'slant 22\u00b0'), 'down then left did not lower the slant')
    expect(find(slanted, '\u276f slant') and not find(slanted, '\u276f heading'), 'down did not move the mark to slant:\n' + screen(slanted))
    hazed = dump(work, 'oblique-3')
    expect(find(hazed, '\u276f haze'), 'clicking haze did not move the mark to it')
    expect(find(hazed, '60%'), 'clicking haze and turning the wheel did not thin the haze to 60%:\n' + screen(hazed))
    looked = dump(work, 'oblique-4')
    expect(find(looked, 'look +'), 'dragging the sky did not turn the camera')
    held = dump(work, 'oblique-5')
    expect(find(held, 'held'), 'space did not hold the camera')
    hidden = dump(work, 'oblique-6')
    expect(not find(hidden, 'THE SKY'), 'h did not hide the panel')
    shown = dump(work, 'oblique-7')
    expect(find(shown, 'THE SKY'), 'a second h did not bring the panel back')
    after = dump(work, 'oblique-9')
    expect(find(after, '\u276f speed') and find(after, '10.0'), 'right three times did not raise the speed to 10')
    # The same script with the speed left as it was, at the same moment: a key step is the key and then 50 ms, so each
    # key is a wait of 50. Stars move between any two frames; a change of speed must not move them more than that.
    steady = os.path.join(work, 'steady')
    os.makedirs(steady, exist_ok=True)
    with open(os.path.join(HERE, 'oblique.script')) as f:
        script = f.read()
    at = script.index('dump oblique-8.cells')
    script = script[:at] + script[at:].replace('key right\n', 'wait 50\n').replace('dump oblique-9.cells', 'dump oblique-steady.cells')
    with open(os.path.join(steady, 'oblique.script'), 'w') as f:
        f.write(script)
    run = subprocess.run([a_gallery(), '--exhibit', 'oblique', '--inside', '--size', '120x36', '--script', 'oblique.script'], cwd=steady,
                         env=dict(os.environ, ARGAND_KIT_TRACE='1', ARGAND_KIT_ANONYMOUS='1', HOME=steady), capture_output=True, text=True, timeout=patient(600))
    expect(run.returncode == 0, f'the Gallery exited with {run.returncode}:\n{run.stdout}{run.stderr}')
    unchanged = dump(steady, 'oblique-steady')
    expect(find(unchanged, '\u276f speed') and not find(unchanged, '10.0'), 'the run without the keys raised the speed too')
    places = [at for at, (scalar, _, _) in unchanged.items() if dots(scalar) and at[0] < 60]
    there = {at for at, (scalar, _, _) in after.items() if dots(scalar)}
    kept = sum(any((x + i, y + j) in there for i in (-1, 0, 1) for j in (-1, 0, 1)) for x, y in places)
    expect(len(places) > 10 and kept > len(places) * .8, f'a change of speed moved the sky: {kept} of {len(places)} stars kept their places')


def foregrounds(grid):
    return {fg for (_, fg, _) in grid.values()} | {bg for (_, _, bg) in grid.values()}


def check_palettes(work, out):
    first = dump(work, 'palettes-0')
    expect(find(first, 'Velvet Circuitry') and find(first, ' 0c0d16') and find(first, 'V E L V E T'), 'the room did not open at velvet')
    expect(all(find(first, name) for name in ('tidal', 'copper', 'pearl', 'ember', 'moss', 'dusk', 'frost')), 'not every palette is listed')
    ember = dump(work, 'palettes-1')
    expect(find(ember, 'Ember Hearth') and find(ember, ' 140b0c') and find(ember, 'A SCREEN IN EMBER'), 'the key 5 did not show ember')
    expect(0xc8553d in foregrounds(ember), 'the ember screen is not drawn in ember\'s first accent')
    moss = dump(work, 'palettes-2')
    expect(find(moss, 'Moss Lantern'), 'down did not move to moss')
    dusk = dump(work, 'palettes-3')
    expect(find(dusk, 'Dusk Orchid'), 'a click on dusk did not choose it:\n' + screen(dusk))
    # The strip of every palette keeps each palette's own colours.
    expect({0x0c0d16, 0x140b0c, 0x0a0e14} <= foregrounds(dusk), 'the strip of every palette is missing a palette')


def check_ramps(work, out):
    # The room holds the palettes the SDK ships, all of them and nothing else.
    root = os.path.join(HERE, '..', '..', '..')
    with open(os.path.join(root, 'palettes', 'argand.json')) as f:
        shipped = json.load(f)
    with open(os.path.join(root, 'apps', 'exhibits', 'ramps', 'scene.json')) as f:
        held = next(step for step in json.load(f)['steps'] if step['op'] == 'palette-set')['json']
    expect([{k: v for k, v in p.items() if k != 'note'} for p in shipped] == held, 'the room holds other palettes than palettes/argand.json')
    grids = [dump(work, f'ramps-{i}') for i in range(5)]

    def shows(grid, index, why):
        p = shipped[index]
        expect(find(grid, f'{p["id"]}  ') and find(grid, f'{index + 1} of {len(shipped)} in the SDK') and find(grid, p['name'].upper()),
               f'{why}: {p["id"]} is not shown:\n' + screen(grid))
        papers = {bg for _, _, bg in grid.values()}
        missing = [c for c in p['colors'] if int(c[1:], 16) not in papers]
        expect(not missing, f'{why}: {p["id"]} is shown without {missing}')

    shows(grids[0], 0, 'the room opens')
    shows(grids[1], 1, 'the room moves on by itself')
    shows(grids[2], 2, 'down chooses the next')
    shows(grids[3], 2, 'a chosen palette stays')
    chosen = next((i for i, p in enumerate(shipped) if find(grids[4], f'{p["id"]}  \u00b7')), None)
    expect(chosen not in (None, 2), 'a click in the list chose nothing:\n' + screen(grids[4]))
    shows(grids[4], chosen, 'a click chooses')
    # Every palette is beside its name, in its own colours.
    everything = {c for _, fg, bg in grids[0].values() for c in (fg, bg)}
    for p in shipped:
        expect(find(grids[0], p['id']), f'{p["id"]} is not in the list of every palette')
        if len(p['colors']) <= 9:
            expect({int(c[1:], 16) for c in p['colors']} <= everything, f'{p["id"]} does not show all its colours')


LATE = (('trefoil knot', 'on time, to everybody'), ('top hat', 'held up by a rabbit'), ('sunglasses', 'could not find the door'), ('pocket watch', 'thought that it was early'),
        ('red shoe', 'the other one is still on the stairs'), ('mirror ball', 'went around one more time'), ('diamond ring', 'stopped to say yes'),
        ('umbrella', 'waited for the rain to begin'), ('bow tie', 'took four attempts'), ('cocktail', 'came by way of the bar'), ('string of pearls', 'had to be untangled'),
        ('paper fan', 'unfolded at the last minute'))


def model_cells(grid):
    """The cells of the floor that a model is drawn in: shapes, blocks and filled cells, below the words and above the
    keys. The stars are braille and single dots, and there are few of them."""
    return {at for at, (c, _, bg) in grid.items() if 9 < at[1] < 34 and (bg != 0x110c0a or 0x2580 <= c <= 0x259f or 0x25e2 <= c <= 0x25e5 or 0x1fb00 <= c <= 0x1fbff)}


def late_shows(work, name, index, count=12, first=0):
    """The dump `name` shows model `index` of LATE, with its excuse, in its place and large."""
    grid = dump(work, name)
    said, excuse = LATE[index]
    expect(find(grid, said) and find(grid, excuse) and find(grid, f'{index + 1 + first} / {count}'), f'{name}: the {said} is not here, or has no excuse:\n' + screen(grid))
    expect(len(model_cells(grid)) > 180, f'{name}: the {said} is drawn in {len(model_cells(grid))} cells')
    return grid


def check_late(work, out):
    shown = [late_shows(work, f'late-{i}', i % 12) for i in range(13)]
    expect(find(shown[3], 'F A S H I O N A B L Y   L A T E'), 'the title is not there:\n' + screen(shown[3]))
    places = [frozenset(model_cells(grid)) for grid in shown[:12]]
    expect(len(set(places)) == 12, 'two of the twelve look the same')
    back = late_shows(work, 'late-back', 11)
    for name in ('wire', 'points'):
        grid = dump(work, f'late-{name}')
        expect(find(grid, name) and model_cells(grid) and {at: cell[0] for at, cell in grid.items() if 9 < at[1] < 34} != {at: cell[0] for at, cell in back.items() if 9 < at[1] < 34}, f'{name} is drawn like the rest')
    # Between two there is nobody on the floor, and no name.
    empty = dump(work, 'late-between')
    expect(len(model_cells(empty)) < 30 and not any(find(empty, said) for said, _ in LATE), f'there is somebody on the floor between two: {len(model_cells(empty))} cells\n' + screen(empty))
    late_shows(work, 'late-three', 2)            # three presses in a row: the third one after the twelfth comes, and the two between do not
    late_shows(work, 'late-press', 3)
    late_shows(work, 'late-drag', 3)
    late_shows(work, 'late-used', 3)
    late_shows(work, 'late-reset', 3)
    late_shows(work, 'late-show', 4)


def light_of(grid):
    """How much light comes from the floor, in cells of full white."""
    grey = lambda color: sum((color >> shift & 255) for shift in (0, 8, 16)) / 765
    return sum(max(grey(fg) if c > 32 else 0, grey(bg)) for at, (c, fg, bg) in grid.items() if 9 < at[1] < 34)


def mirror_said(grid):
    """What the readout at the top says about the mirror, or nothing."""
    # A star may stand between the two words, after them, or touch one of them.
    rows = [''.join(c if c.isascii() else ' ' for c in line).split() for line in screen(grid).split('\n')[:12]]
    return next((word for row in rows if 'mirror' in row for word in row[row.index('mirror') + 1:] if word in ('clear', 'soft', 'off')), None)


def check_late_mirror(work, out):
    # The mirror ball reflects the stars: it is dark between them, and they run over it. m makes it glass, step by step.
    clear, later, soft, plain, again = (late_shows(work, f'mirror-{name}', 5) for name in ('clear', 'later', 'soft', 'off', 'again'))
    expect([mirror_said(grid) for grid in (clear, soft, plain, again)] == ['clear', 'soft', 'off', 'clear'], 'the keys do not say how the mirror is:\n' + screen(soft))
    expect(light_of(clear) * 1.2 < light_of(soft) and light_of(soft) * 1.2 < light_of(plain), f'm changes nothing: {light_of(clear)}, {light_of(soft)}, {light_of(plain)}')
    floor = lambda grid: {at: cell for at, cell in grid.items() if 9 < at[1] < 34}
    expect(floor(clear) != floor(later), 'no star runs over the ball')
    wire, points = dump(work, 'mirror-wire'), dump(work, 'mirror-points')
    expect(model_cells(wire) and model_cells(points) and floor(wire) != floor(points), 'the ball has no lines or no points')
    # The setting of the environment is how it begins, and a word that is none of the three says so.
    gallery = os.path.abspath(sys.argv[sys.argv.index('--gallery') + 1])
    script = os.path.join(work, 'mirror-set.script')
    for word, said in (('off', 'off'), ('soft', 'soft'), ('foggy', 'clear')):
        with open(script, 'w') as f:
            f.write(f'wait 3200\ndump mirror-{word}-first.cells\n' + 'key n\n' * 5 + f'wait 2700\ndump mirror-{word}-set.cells\n')
        run = subprocess.run([gallery, '--exhibit', 'orrery', '--inside', '--size', '120x36', '--script', script], cwd=work, env=dict(os.environ, ARGAND_KIT_ANONYMOUS='1', HOME=work, ARGAND_MIRROR=word), capture_output=True, text=True, timeout=patient(120))
        expect(run.returncode == 0, f'{word}: the Gallery exited with {run.returncode}: {run.stdout}{run.stderr}')
        first, grid = dump(work, f'mirror-{word}-first'), dump(work, f'mirror-{word}-set')
        expect(mirror_said(grid) == said and mirror_said(first) is None, f'ARGAND_MIRROR={word} is not {said}:\n' + screen(grid))
        expect(bool(find(first, 'ARGAND_MIRROR is clear')) == (word == 'foggy'), f'ARGAND_MIRROR={word}:\n' + screen(first))


def check_late_own(work, out):
    own = dump(work, 'own-0')
    expect(find(own, 'own.obj') and find(own, 'came with you') and find(own, '1 / 13') and len(model_cells(own)) > 100, 'the model of one\'s own is not the first, or did not stay:\n' + screen(own))
    late_shows(work, 'own-1', 0, 13, 1)
    late_shows(work, 'own-2', 11, 13, 1)
    # What is no model is refused with the reason, and the twelve come without it.
    gallery = os.path.abspath(sys.argv[sys.argv.index('--gallery') + 1])

    def session(name, text=None, *options, obj=True):
        path, env = os.path.join(work, f'{name}.obj'), dict(os.environ, ARGAND_KIT_ANONYMOUS='1', HOME=work)
        env.pop('ARGAND_OBJ', None)
        if text is not None:
            with open(path, 'w') as f:
                f.write(text)
        if obj:
            env['ARGAND_OBJ'] = path
        script = os.path.join(work, f'{name}.script')
        with open(script, 'w') as f:
            f.write(f'wait 5000\ndump {name}-0.cells\nwait 12000\ndump {name}-1.cells\nkey n\nwait 100\ndump {name}-2.cells\n')
        # 17 seconds of script; an instrumented Gallery has taken over 120 to play them on a busy runner.
        run = subprocess.run([gallery, '--exhibit', 'orrery', '--inside', '--size', '120x36', *options, '--script', script], cwd=work, env=env, capture_output=True, text=True, timeout=patient(600))
        expect(run.returncode == 0, f'{name}: the Gallery exited with {run.returncode}: {run.stdout}{run.stderr}')
        return [dump(work, f'{name}-{i}') for i in range(3)]

    for name, text, reason in (('missing', None, 'cannot open it'), ('empty', '', 'it is empty'), ('words', 'a letter home\n', 'words.obj has no vertices'),
                               ('faceless', 'v 0 0 0\nv 1 0 0\nv 0 1 0\n', 'faceless.obj has no faces'), ('astray', 'v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 9\n', 'a face names a vertex')):
        grid = session(name, text)[0]
        expect(find(grid, 'ARGAND_OBJ: ') and find(grid, reason) and find(grid, '1 / 12') and len(model_cells(grid)) > 180, f'{name}: it is not refused with "{reason}":\n' + screen(grid))
    # With less motion nobody makes an entrance: the first stands there, and the next is there at once.
    stands, later, following = session('still', None, '--reduced', obj=False)
    floor = lambda grid: {at: cell for at, cell in grid.items() if at[1] > 2}
    expect(find(stands, LATE[0][0]) and len(model_cells(stands)) > 180, 'with less motion the first model is not there:\n' + screen(stands))
    expect(floor(stands) == floor(later), 'with less motion something still moves')
    expect(find(following, LATE[1][0]) and len(model_cells(following)) > 180, 'with less motion the next one is not there at once:\n' + screen(following))


def check_palette_hall(work, out):
    hall = dump(work, 'palette-hall-0')
    expect(find(hall, 'Ember Hearth'), 'the hall did not take the ember palette')
    inside = dump(work, 'palette-hall-1')
    expect(find(inside, 'kept across palettes'), 'the text typed before the palette changed was lost:\n' + screen(inside))
    colours = foregrounds(inside)
    expect(0x140b0c in colours and 0x120a13 not in colours, 'Prompt Materials was not redrawn in ember')
    own = dump(work, 'palette-hall-2')
    colours = foregrounds(own)
    expect(0x120a13 in colours and 0x140b0c not in colours, '0 did not give the exhibit its own colours back')
    expect(find(own, 'kept across palettes'), 'the text was lost going back to the own colours')


def braille(grid, x0, y0, x1, y1):
    return sum(1 for (x, y), (scalar, _, _) in grid.items() if x0 <= x < x1 and y0 <= y < y1 and 0x2801 <= scalar <= 0x28ff)


def check_radio(work, out):
    first = dump(work, 'radio-0')
    expect(find(first, 'H A R B O U R') and find(first, '01 / 08'), 'the radio did not open on the first piece')
    expect(braille(first, 0, 14, 90, 31) > 40, 'the spectrum is empty')
    later = dump(work, 'radio-1')
    expect(find(later, 'S L O W') and find(later, '02 / 08'), 'the right key did not move to the next piece')
    paused = dump(work, 'radio-2')
    expect(find(paused, 'paused') and find(paused, 'play'), 'space did not pause')
    clicked = dump(work, 'radio-3')
    expect(find(clicked, 'F E R R Y') and find(clicked, '04 / 08') and find(clicked, 'playing'),
           'a click on Night Ferry did not play it:\n' + screen(clicked))
    quieter = dump(work, 'radio-4')
    expect(braille(quieter, 0, 14, 90, 31) < braille(clicked, 0, 14, 90, 31), 'turning the volume down did not lower the spectrum')
    moved = dump(work, 'radio-5')
    expect(find(moved, '05 / 08'), 'the next button did not move on:\n' + screen(moved))


def check_writing(work, out):
    first = dump(work, 'writing-0')
    expect(find(first, 'W R I T I N G') and find(first, 'The harbour lights came on one by one.'), 'the room did not open with its draft')
    expect(find(first, '14 words'), 'the draft is not counted')
    typed = dump(work, 'writing-1')
    expect(find(typed, 'The tide came in.') and find(typed, '18 words'), 'typing did not reach the draft or the count')
    set1 = dump(work, 'writing-2')
    expect(find(set1, 'SET IN TYPE') and find(set1, 'ink-tide') and find(set1, 'set 1 time'), 'F5 did not set the draft in type')
    reader = screen(set1)
    expect(reader.count('The tide came in.') >= 2, 'the reader does not hold the draft:\n' + screen(set1))
    turned = dump(work, 'writing-3')
    expect(find(turned, 'velvet-dissolve') and find(turned, 'set 2 times'), 'F6 did not set it again by the next transition')
    saved = dump(work, 'writing-4')
    expect(find(saved, 'set 3 times') and screen(saved).count('Then it went out.') >= 2, 'ctrl+s did not set the new text')
    clicked = dump(work, 'writing-5')
    expect(find(clicked, 'set 4 times'), 'the button did not set it:\n' + screen(clicked))


def check_logbook(work, out):
    # The console of a page as site/src/js/console.mjs writes it: every line, its levels counted, its repeats together.
    first = dump(work, 'logbook-0')
    expect(find(first, 'the console of this page') and find(first, '18 LINES OVER THE LAST MINUTE'), 'the page\'s console was not read:\n' + screen(first))
    levels = find(first, 'LEVELS')
    for k, (level, count) in enumerate((('every line', 18), ('error', 2), ('warn', 7), ('info', 6), ('log', 2), ('debug', 1))):
        text = row(first, levels[1] + 1 + k)[:38]
        expect(level in text and str(count) in text.split(), f'{level} is not counted as {count}:\n' + screen(first))
    expect(find(first, '06:00:04') and find(first, 'the night is 13 hours long {"moon":"new"}'), 'a line is not shown whole:\n' + screen(first))
    expect(find(first, '"quoted" and \\ back, \u00e9 and \u65e5'), 'quotes, a backslash or other letters were lost:\n' + screen(first))
    repeats = find(first, 'SAID MORE THAN ONCE')
    expect(repeats and ' 7  retry 7 of 10' in row(first, repeats[1] + 1), 'what repeats is not put together:\n' + screen(first))
    errors = dump(work, 'logbook-1')
    expect(find(errors, ' 2 LINES OVER') and find(errors, 'lantern is not def') and find(errors, 'Refused and not handled') and not find(errors, 'tick'),
           'right did not show the errors alone:\n' + screen(errors))
    searched = dump(work, 'logbook-2')
    expect(find(searched, '/ WASM') and find(searched, ' 1 LINES') and find(searched, '/wasm/gallery.wasm in 212 ms') and not find(searched, 'hello'),
           'typing did not search:\n' + screen(searched))
    again = dump(work, 'logbook-3')
    expect(find(again, '18 LINES') and find(again, 'type to search') and find(again, 'tick'), 'delete did not show everything again:\n' + screen(again))
    back = dump(work, 'logbook-4')
    expect(find(back, '3 BACK') is None and find(back, 'tick'), 'a log that fits was scrolled:\n' + screen(back))
    only = dump(work, 'logbook-5')
    expect(find(only, ' 7 LINES OVER') and find(only, 'retry 1 of 10') and not find(only, 'hello'), 'a click on what repeats did not show it alone:\n' + screen(only))


def seed_logs(work, source):
    """A folder of logs to open: text, one only its owner can read, one that is not text, and a folder in it."""
    logs = os.path.join(work, 'logs')
    os.makedirs(os.path.join(logs, 'web'))
    with open(os.path.join(logs, 'app.log'), 'w') as f:
        for i in range(40):
            f.write(f'2026-03-14T06:{i:02d}:00 app: request {i} answered\n')
    with open(os.path.join(logs, 'web', 'access.log'), 'w') as f:
        f.write('2026-03-14 06:00:01 web: started\n2026-03-14 06:00:05 web: error: no upstream\n')
    with open(os.path.join(logs, 'tool.txt'), 'w') as f:
        f.write('error: no such target\n[WARNING] old option\nINFO:     worker: no errors were found\nlinker: ready\nDebug: 3 files\nerrors: none here\n')
    with open(os.path.join(logs, 'wtmp'), 'wb') as f:
        f.write(b'\x07\x00\x00\x00login')
    with open(os.path.join(logs, 'secret.log'), 'w') as f:
        f.write('nobody reads this\n')
    os.chmod(os.path.join(logs, 'secret.log'), 0)
    with open(os.path.join(logs, '.hidden.log'), 'w') as f:
        f.write('hidden\n')
    shutil.copy(os.path.join(source, 'logbook_records.txt'), logs)
    return logs


def check_logbook_open(work, out):
    # A folder is listed with what it holds; what cannot be read is said; a file in it opens, and another one after it.
    shot = lambda name: dump(work, f'open-{name}')
    first = shot('list')
    for word in ('OPEN A LOG', os.path.basename(work)[-12:], 'web/', 'app.log', 'wtmp', 'secret.log', '..', 'type a name or a path'):
        expect(find(first, word), f'"{word}" is not in the list:\n' + screen(first))
    expect(not find(first, '.hidden'), 'a hidden file is listed')
    expect(find(first, 'web/')[1] < find(first, 'app.log')[1], 'the folders are not before the files')
    binary = shot('binary')
    expect(find(binary, 'wtmp is not a text file.') and find(binary, 'OPEN A LOG') and not find(binary, 'app.log'), 'a file that is not text was opened, or typing did not narrow the list:\n' + screen(binary))
    if os.geteuid():
        secret = shot('secret')
        expect(find(first, 'needs sudo') and find(secret, 'Only root can read secret.log.') and find(secret, 'sudo'), 'nothing says that a file needs sudo:\n' + screen(secret))
    else:
        print('  as root every file can be read: that one needs sudo was not checked')
    web = shot('web')
    expect(find(web, 'access.log') and not find(web, 'app.log'), 'the folder was not opened:\n' + screen(web))
    opened = shot('opened')
    expect(find(opened, 'access.log') and find(opened, ' 2 LINES ') and find(opened, 'no upstream') and not find(opened, 'OPEN A LOG'), 'the log was not opened:\n' + screen(opened))
    again = shot('again')
    expect(find(again, 'OPEN A LOG') and find(again, 'access.log'), 'ctrl+o did not list the folder of the open log:\n' + screen(again))
    closed = shot('closed')
    expect(not find(closed, 'OPEN A LOG') and find(closed, 'no upstream'), 'Escape did not close the list, or left the room:\n' + screen(closed))
    records = shot('records')
    # Five of the journal, three of macOS, and a line that no system writes, as it is.
    for word in (' 9 LINES ', 'Started Session 4', 'usb 1-2: device descriptor', 'A line and another "quoted"', '(a message too long for a line)', 'airportd', 'Wi-Fi link is up',
                 'could not read the keychain', 'exec /usr/bin/true', 'zsh'):
        expect(find(records, word), f'"{word}" of the systems\' own logs is not shown:\n' + screen(records))
    clock = time.strftime('%H:%M:%S', time.localtime(1773468000))
    expect(clock in row(records, find(records, 'Started Session 4')[1]), f'an entry of the journal is not at {clock}, this machine\'s time:\n' + screen(records))
    levels = find(records, 'LEVELS')
    for k, (level, count) in enumerate((('every line', 9), ('error', 2), ('warn', 1), ('info', 3), ('log', 2), ('debug', 1))):
        text = row(records, levels[1] + 1 + k)[:38]
        expect(level in text and str(count) in text.split(), f'{level} is not counted as {count}:\n' + screen(records))
    typed = shot('typed')
    expect(find(typed, ' 40 LINES ') and find(typed, 'request 39 answered'), 'a path that was typed was not opened:\n' + screen(typed))
    # A line that states its level has that one, whatever else it says, and the level is not who said it.
    stated = shot('stated')
    for k, (level, count) in enumerate((('every line', 6), ('error', 1), ('warn', 1), ('info', 3), ('log', 0), ('debug', 1))):
        text = row(stated, find(stated, 'LEVELS')[1] + 1 + k)[:38]
        expect(level in text and str(count) in text.split(), f'{level} is not counted as {count}:\n' + screen(stated))
    expect(' worker ' in row(stated, find(stated, 'no errors were found')[1]) and 'WARNING' not in screen(stated), 'who says a line is not shown, or its level is taken for that:\n' + screen(stated))
    # A log the system writes, where there is one: what it says, or that it needs sudo. Nothing of it is left running.
    if sys.platform.startswith('linux') and shutil.which('journalctl'):
        run = subprocess.run([a_gallery(), '--log', 'journal', '--size', '120x36', '--script', os.path.join(HERE, 'logbook_journal.txt')], cwd=work,
                             env=dict(os.environ, ARGAND_KIT_TRACE='1', ARGAND_KIT_ANONYMOUS='1', HOME=work), capture_output=True, text=True, timeout=patient(600))
        expect(run.returncode == 0, f'the Gallery exited with {run.returncode}:\n{run.stdout}{run.stderr}')
        journal = dump(work, 'journal')
        expect(find(journal, "the system's journal") and (find(journal, 'sudo') or find(journal, ' LINES OVER ') or find(journal, 'ended without writing') or find(journal, 'written nothing')),
               'the journal was not opened, and nothing says why')
        print('  the journal of this machine:', 'needs sudo' if find(journal, 'sudo') else 'read')
    else:
        print('  no journalctl here: the journal was not opened')


def a_gallery():
    return os.path.abspath(sys.argv[sys.argv.index('--gallery') + 1])


def check_tidewatch(work, out):
    first = dump(work, 'tidewatch-0')
    expect(find(first, 'T I D E W A T C H') and find(first, 'CPU') and find(first, 'MEMORY') and find(first, 'NETWORK'),
           'the console did not open with its panels:\n' + screen(first))
    back = dump(work, 'tidewatch-1')
    expect(find(back, ' s ago') and find(back, 'cpu '), 'the left key did not inspect a past reading:\n' + screen(back))
    wheeled = dump(work, 'tidewatch-2')
    expect(find(wheeled, ' s ago'), 'the wheel did not keep the inspection')
    live = dump(work, 'tidewatch-3')
    expect(not find(live, 's ago'), 'moving right past the newest reading did not return to live')
    held, still = dump(work, 'tidewatch-4'), dump(work, 'tidewatch-5')
    expect(find(held, 'held'), 'space did not hold the charts')
    expect(changed(held, still, 2, 4, 70, 26) < 40, 'the held CPU chart kept moving')
    again = dump(work, 'tidewatch-6')
    expect(not find(again, 'held'), 'r did not return to live')


def check_palette_swatches(work, out):
    shown = dump(work, 'palette-swatches-0')
    expect(find(shown, 'Velvet Circuitry') and find(shown, 'ink      0c0d16'),
           'with the hall in ember, the velvet swatches no longer show velvet:\n' + screen(shown))
    colours = foregrounds(shown)
    expect(0x0c0d16 in colours and 0x140b0c in colours, 'the velvet swatch or the ember furniture is missing')


# ---- starwrite: the journal ------------------------------------------------------

JOURNAL_TODAY = '2026-03-14'          # a Saturday; ARGAND_KIT_TODAY fixes the room's date
SEED_TIME = 1700000000                # the modification time of every page the test puts in the journal
JOURNAL_SEEDS = {
    '2026-03-13.txt': b'Rain all day. The harbour was grey and the ferry late.\n',
    '2026-03-12.txt': b'\xff\xfe not text \x00 \xc3\x28\n',                  # not UTF-8, and a control character
    '2026-03-11.txt': b'a' * (1 << 20) + b'a',                              # one byte over 1 MB
    '2026-03-08.txt': b'Walked to the market; bought oranges and a blue notebook.\n',
    '2026-03-01.txt': b'The lights came on one by one.\n',
}
JOURNAL_DIRECTORY = '2026-03-09.txt'  # a directory where a page should be
PRIVATE = ('tide', 'harbour', 'oranges', 'Rain all day', 'notebook', 'ferry', 'zzz')   # words that must never be printed


def journal_directory(work):
    """Where the room keeps the journal under ARGAND_KIT_ANONYMOUS: under HOME, whatever XDG_DATA_HOME says."""
    return os.path.join(work, '.local', 'share', 'argand', 'journal-anonymous')


def seed_starwrite(work, seeded=True):
    """A journal with known pages, made fresh for each run (the work directory may be reused); none at all
    when the test is the first day, so that the room has to make the directory itself."""
    shutil.rmtree(os.path.join(work, '.local'), ignore_errors=True)
    shutil.rmtree(os.path.join(work, 'decoy'), ignore_errors=True)
    if not seeded:
        return
    where = journal_directory(work)
    os.makedirs(where)
    os.chmod(where, 0o700)
    for name, data in JOURNAL_SEEDS.items():
        path = os.path.join(where, name)
        with open(path, 'wb') as f:
            f.write(data)
        os.chmod(path, 0o600)
        os.utime(path, (SEED_TIME, SEED_TIME))
    os.mkdir(os.path.join(where, JOURNAL_DIRECTORY))


def check_starwrite(work, out):
    first = dump(work, 'starwrite-0')
    expect(find(first, 'S T A R W R I T E') and find(first, 'S A T U R D A Y') and find(first, 'M A R C H') and find(first, 'today'),
           'the room did not open on today with its date set out:\n' + screen(first))
    expect(find(first, 'Begin anywhere') and find(first, '0 words'), 'an empty day does not say it is empty and ready')
    expect(find(first, 'M   T   W   T   F   S   S') and find(first, '14'), 'the month is not shown')
    # The days with words carry a star, the Sunday column too (its cell is the one a narrow panel clips).
    expect(re.search(r' 8 [\u22c6\u2727\u2726]', screen(first)), 'the 8th, written, has no star in the month:\n' + screen(first))
    expect(re.search(r' 1 [\u22c6\u2727\u2726]', screen(first)), 'the 1st, a Sunday, has no star in the month:\n' + screen(first))
    expect(re.search(r'12 \u00d7', screen(first)) and re.search(r' 9 \u00d7', screen(first)), 'unreadable days are not marked')
    expect(not find(first, 'oranges') and not find(first, 'Rain all day'), 'a past page is on the screen of today')
    written = dump(work, 'starwrite-1')
    expect(find(written, 'The tide came in at six, and the harbour lights came on one by one.'), 'the pasted page is not on the screen:\n' + screen(written))
    expect(re.search(r'\b(1[5-9]|2\d) words\b', screen(written)), 'the words are not counted:\n' + screen(written))
    expect(re.search(r'saved (\d{4}-\d\d-\d\d )?\d\d:\d\d', screen(written)), 'the page was not kept a moment after the last key:\n' + screen(written))
    expect(not find(written, 'Begin anywhere'), 'the invitation stays over a written page')
    typed_once = dump(work, 'starwrite-u0')
    expect(find(typed_once, 'then it went out.EXTRA') and not find(typed_once, 'tthheenn'), 'the typed line is not on the screen once:\n' + screen(typed_once))
    undone = dump(work, 'starwrite-u1')
    expect(find(undone, 'then it went out.') and not find(undone, 'EXTRA'), 'ctrl+z did not undo the paste:\n' + screen(undone))
    redone = dump(work, 'starwrite-u2')
    expect(find(redone, 'then it went out.EXTRA'), 'ctrl+y did not redo the paste:\n' + screen(redone))
    earlier = dump(work, 'starwrite-2')
    expect(find(earlier, 'F R I D A Y') and find(earlier, 'yesterday') and find(earlier, 'Rain all day. The harbour was grey and the ferry late.'),
           'page up did not open the 13th:\n' + screen(earlier))
    expect(not find(earlier, 'The tide came in'), 'today\'s words are on the 13th')
    back = dump(work, 'starwrite-3')
    expect(find(back, 'S A T U R D A Y') and find(back, 'The tide came in at six, and the harbour lights came on one by one.'),
           'page down did not return to today\'s page, read from its file:\n' + screen(back))
    kept = dump(work, 'starwrite-3b')
    expect(find(kept, 'then it went out.') and find(kept, 'The tide came in'), 'undo on a page just opened changed it (history must not cross days):\n' + screen(kept))
    still = dump(work, 'starwrite-4')
    expect(find(still, 'S A T U R D A Y') and find(still, 'today'), 'page down went past today')
    bad = dump(work, 'starwrite-5')
    expect(find(bad, 'cannot be read here') and find(bad, 'left exactly as it is') and find(bad, 'T H U R S D A Y'),
           'the invalid page of the 12th is not shown as unreadable:\n' + screen(bad))
    expect(find(bad, 'unreadable'), 'the footer does not say unreadable')
    typed = dump(work, 'starwrite-6')
    expect(not find(typed, 'zzz') and find(typed, 'cannot be read here'), 'typing reached an unreadable day:\n' + screen(typed))
    huge = dump(work, 'starwrite-7')
    expect(find(huge, 'cannot be read here') and find(huge, 'W E D N E S D A Y'), 'the page of the 11th, over 1 MB, is not shown as unreadable:\n' + screen(huge))
    folder = dump(work, 'starwrite-8')
    expect(find(folder, 'cannot be read here') and find(folder, 'M O N D A Y'), 'a directory in a page\'s place is not shown as unreadable:\n' + screen(folder))
    found = dump(work, 'starwrite-9')
    expect(find(found, '/ oranges') and find(found, '1 day match'), 'the search did not find the one day with oranges:\n' + screen(found))
    expect(find(found, ' 8 MAR'), 'the match is not listed with its date')
    opened = dump(work, 'starwrite-10')
    expect(find(opened, 'bought oranges and a blue notebook') and find(opened, 'S U N D A Y'), 'enter did not open the day that matched:\n' + screen(opened))
    clicked = dump(work, 'starwrite-11')
    expect(find(clicked, 'F R I D A Y') and find(clicked, 'Rain all day'), 'a click on the 13th did not open it:\n' + screen(clicked))
    expect(not find(clicked, '/ oranges'), 'f3 did not clear the search')

    # on disk
    where = journal_directory(work)
    expect(os.path.isdir(where) and stat.S_IMODE(os.stat(where).st_mode) == 0o700, 'the journal directory is not mode 0700')
    names = sorted(os.listdir(where))
    expect(names == sorted(['2026-03-14.txt', '2026-03-13.txt', '2026-03-12.txt', '2026-03-11.txt', '2026-03-09.txt', '2026-03-08.txt', '2026-03-01.txt']),
           f'the journal holds {names}: no other file may be left, and only today\'s was to be made')
    page = os.path.join(where, '2026-03-14.txt')
    expect(stat.S_IMODE(os.stat(page).st_mode) == 0o600, 'today\'s file is not mode 0600')
    data = open(page, 'rb').read().decode('utf-8')
    lines = data.split('\n')
    expect(lines[0] == 'The tide came in at six, and the harbour lights came on one by one.' and len(lines) == 2,
           f'today\'s file is not the page that was written: {data!r}')
    # The typed line is in the file once, letter for letter (a letter delivered twice shows here at once).
    expect(lines[1] == 'then it went out.', f'the typed line is not what was typed: {lines[1]!r}')
    for name, content in JOURNAL_SEEDS.items():
        info = os.stat(os.path.join(where, name))
        expect(open(os.path.join(where, name), 'rb').read() == content and info.st_mtime_ns == SEED_TIME * 10 ** 9 and stat.S_IMODE(info.st_mode) == 0o600,
               f'{name} was changed; a page that was only read, or cannot be read, is left as it was')
    expect(os.path.isdir(os.path.join(where, JOURNAL_DIRECTORY)) and not os.listdir(os.path.join(where, JOURNAL_DIRECTORY)), 'the directory in a page\'s place was changed')
    expect(not os.path.exists(os.path.join(work, '.local', 'share', 'argand', 'journal')), 'the person\'s own journal path was used under ARGAND_KIT_ANONYMOUS')
    expect(not os.path.exists(os.path.join(work, 'decoy')), 'XDG_DATA_HOME was used under ARGAND_KIT_ANONYMOUS')
    # nothing written or read goes out on stdout or stderr
    for word in PRIVATE:
        expect(word not in out, f'"{word}" from the journal was printed')
    expect('exhibit starwrite' not in out, 'the scene refused a command')


def first_paragraph():
    """The long line starwrite_first.script pastes: the script's own line, so the two cannot differ."""
    with open(os.path.join(HERE, 'starwrite_first.script')) as f:
        return next(line[len('paste '):].rstrip('\n') for line in f if line.startswith('paste Wednesday'))


FIRST_PARAGRAPH = first_paragraph()


def check_starwrite_first(work, out):
    """The first day of a journal that does not exist yet: the room says what it is, makes the directory and the
    page when something is written, and keeps the page when the program ends without waiting."""
    first = dump(work, 'first-0')
    expect(find(first, 'A page for each day, kept as plain text on this machine') and find(first, 'Begin anywhere'),
           'the first day does not say what the journal is:\n' + screen(first))
    expect(find(first, 'S A T U R D A Y') and find(first, 'today') and find(first, '0 words'), 'the first day is not today, empty')
    long = dump(work, 'first-1')
    words = [re.sub('[^A-Za-z]', '', w) for w in FIRST_PARAGRAPH.split()]
    rows = [row(long, y)[4:83] for y in range(size(long)[1])]
    lines = [r for r in rows if any(w and w in r for w in words if len(w) > 6)]
    expect(len(lines) >= 4, 'the long line does not take several rows:\n' + screen(long))
    for r in lines:
        for token in r.split():
            letters = re.sub('[^A-Za-z]', '', token)
            expect(not letters or letters in words, f'a word is broken across rows ({token!r}):\n' + screen(long))
    where = journal_directory(work)
    expect(os.path.isdir(where) and stat.S_IMODE(os.stat(where).st_mode) == 0o700, 'the journal directory was not made with mode 0700')
    page = os.path.join(where, JOURNAL_TODAY + '.txt')
    expect(sorted(os.listdir(where)) == [JOURNAL_TODAY + '.txt'], f'the journal holds {sorted(os.listdir(where))}: a temporary file is left or a page is missing')
    expect(stat.S_IMODE(os.stat(page).st_mode) == 0o600, 'the page is not mode 0600')
    expect(open(page, 'rb').read() == ('First line, caf\u00e9.\n' + FIRST_PARAGRAPH + '\nSecond line.').encode(), f'the page is not what was written, kept at the end: {open(page, "rb").read()!r}')
    for word in ('First line', 'caf', 'Second line'):
        expect(word not in out, f'"{word}" from the journal was printed')


# ---- the look of a piece -----------------------------------------------------------

PAPER = ('#f6f1e7 #fffaf0 #ece4d4 #cfc4b0 #a89c86 #7a6f5c #3a342a #14110c '
         '#2f5d8a #8a3f6b #2d7a6b #9a5a1e #5a4a9a #2f7d43 #a8730a #b3392f').split()
ROLES = 'ink deep raised line faint dim text bright a b c d e good warn bad'.split()


def looks_path(work):
    return os.path.join(work, '.local', 'share', 'argand', 'gallery-anonymous', 'looks.json')


def looks(work):
    expect(os.path.exists(looks_path(work)), 'nothing was kept: there is no looks.json')
    with open(looks_path(work)) as f:
        return json.load(f)


def seed_looks(work, test):
    os.makedirs(os.path.dirname(looks_path(work)), exist_ok=True)
    story = dict(zip(ROLES, PAPER))
    whole = {'own': [{'number': 3, 'colors': story},
                     {'number': 3, 'colors': dict(story, ink='#000000')},           # the number is taken
                     {'number': 4, 'colors': {'ink': '#000000'}},                   # fifteen colours are missing
                     {'number': 5, 'colors': dict(story, ink='black')}],            # not a colour as the file has them
             'exhibits': [{'exhibit': 'signal', 'style': 'sextant', 'colors': 'own:3'},
                          {'exhibit': 'radio', 'style': 'no such style', 'colors': 'own:4'},
                          {'exhibit': 'a room of tomorrow', 'style': 'wedge', 'colors': 'page:moss'}]}
    with open(looks_path(work), 'w') as f:
        f.write('{"own": [' if test == 'look_unread' else json.dumps(whole))


def ground(grid):
    """The colour most of the picture stands on."""
    count = {}
    for _, _, bg in grid.values():
        count[bg] = count.get(bg, 0) + 1
    return max(count, key=count.get)


def grounds(grid):
    return {bg for _, _, bg in grid.values()}


def pieces(grid, first, last):
    return sum(1 for scalar, _, _ in grid.values() if first <= scalar <= last)


def check_look(work, out):
    made, sheet, chosen, back, picker, own, kept = (dump(work, f'look-{i}') for i in range(7))
    expect(find(sheet, 'L O O K') and find(sheet, 'DRAWN WITH') and find(sheet, 'COLOURS') and find(sheet, 'MAKE IT YOURS'),
           'F4 did not open the sheet:\n' + screen(sheet))
    expect(find(sheet, 'S I G N A L'), 'the room cannot be seen over the sheet')
    expect(not find(made, 'L O O K'), 'the sheet was there before F4')
    expect(find(chosen, '\u276f sextants') and find(chosen, '\u00b7 Tidal'), 'the sheet is not on sextants and Tidal:\n' + screen(chosen))
    above = {at: cell for at, cell in chosen.items() if at[1] < 18}
    expect(0x061118 in grounds(above) and 0x061118 not in grounds(made) and not grounds(above) & {0x0c0d16, 0x11121d},
           f'the room is not in Tidal: it stands on {ground(above):06x}')
    expect(pieces(above, 0x1fb00, 0x1fb3b) > 20 and pieces(above, 0x2801, 0x28ff) == 0, 'the room is not drawn with sextants')
    expect(ground(back) == ground(made) and pieces(back, 0x1fb00, 0x1fb3b) == 0 and not find(back, 'L O O K'),
           'Escape did not put the room back as it was:\n' + screen(back))
    expect(find(picker, 'ground') and find(picker, 'OKLCH') and find(picker, 'enter: keep'), 'Enter on a colour did not open the colour picker:\n' + screen(picker))
    expect(find(own, 'Yours 1') and find(own, '#203040') and find(own, 'YOURS'), 'the colour typed did not come to be one of one\'s own:\n' + screen(own))
    expect(0x203040 in grounds(kept) and not find(kept, 'L O O K'), 'the room does not stand on the colour chosen')
    held = looks(work)
    expect([s['number'] for s in held['own']] == [1] and held['own'][0]['colors']['ink'] == '#203040', f'the own colours are not kept: {held["own"]}')
    expect(held['exhibits'] == [{'exhibit': 'signal', 'style': 'as-drawn', 'colors': 'own:1'}], f'the look is not kept: {held["exhibits"]}')


def check_look_glow(work, out):
    """A small window: the sheet leaves the piece its nine rows, and the ways to draw go past below DRAWN WITH."""
    first, glow, last, top, kept = (dump(work, f'look-glow-{i}') for i in range(5))
    expect(find(first, '1 of 13') and find(first, '\u00b7 as made') and not find(first, 'lit braille'), 'the sheet does not begin at the first way to draw:\n' + screen(first))
    expect(find(glow, '11 of 13') and find(glow, '\u276f lit braille'), 'lit braille did not come in sight:\n' + screen(glow))
    above = {at: cell for at, cell in glow.items() if at[1] < 9}
    expect(pieces(above, 0x2801, 0x28ff) > 20 and pieces(above, 0x1fb00, 0x1fbff) == 0, 'the piece above the sheet is not drawn in glow:\n' + screen(glow))
    expect(find(last, '13 of 13') and find(last, '\u276f sextant mix') and find(last, 'alpha   '), 'End did not go to the last way to draw:\n' + screen(last))
    expect(find(top, '1 of 13') and find(top, '\u276f as made'), 'Home did not go back to the first:\n' + screen(top))
    expect(not find(kept, 'L O O K') and looks(work)['exhibits'] == [{'exhibit': 'signal', 'style': 'shapes-sextants', 'colors': ''}], f'the way chosen was not kept: {looks(work)}')


def check_look_hall(work, out):
    ember, moss, beside, clicked, done = (dump(work, f'look-hall-{i}') for i in range(5))
    expect(find(ember, '\u276f Ember'), 'with the hall in ember the sheet did not open on ember:\n' + screen(ember))
    expect(find(moss, 'Moss Lantern') or ground(moss) != ground(ember), 'the piece in front did not come to be in moss')
    expect(ground(beside) != ground(moss), 'the next piece has the colours chosen for the one before it')
    expect(find(clicked, '\u00b7 braille') and find(clicked, '\u276f Pearl'), 'the clicks chose neither braille nor Pearl:\n' + screen(clicked))
    expect(not find(done, 'L O O K'), 'a click beside the sheet did not close it')
    held = {room['exhibit']: room for room in looks(work)['exhibits']}
    expect(held.get('prompts') == {'exhibit': 'prompts', 'style': 'as-drawn', 'colors': 'page:moss'}, f'moss was not kept for the prompts: {held}')
    expect(len(held) == 2, f'a look was kept for another piece than the two: {held}')
    other = next(room for name, room in held.items() if name != 'prompts')
    expect(other['style'] == 'braille' and other['colors'] == 'page:pearl', f'what was clicked was not kept: {other}')


def check_look_kept(work, out):
    paper, sheet, gone = (dump(work, f'look-kept-{i}') for i in range(3))
    expect(0xf6f1e7 in grounds(paper), f'the room did not open in the colours that were kept, but on {ground(paper):06x}')
    expect(pieces(paper, 0x1fb00, 0x1fb3b) > 20, 'the room did not open in sextants, as it was kept')
    expect(find(sheet, '\u276f Yours 3') and not find(sheet, 'Yours 4') and not find(sheet, 'Yours 5'), 'the sheet did not open on the own palette:\n' + screen(sheet))
    expect(0xf6f1e7 not in grounds(gone), 'Delete did not take the own palette away')
    held = looks(work)
    expect(held['own'] == [], f'the palette that was taken away is still kept: {held["own"]}')
    rooms = {room['exhibit']: room for room in held['exhibits']}
    expect(rooms['signal'] == {'exhibit': 'signal', 'style': 'sextant', 'colors': ''}, f'the way it is drawn went with the colours: {rooms}')
    expect(rooms.get('a room of tomorrow', {}).get('colors') == 'page:moss', 'the look of a room this Gallery does not have was dropped')


def check_look_unread(work, out):
    said, chosen = dump(work, 'look-unread-0'), dump(work, 'look-unread-1')
    expect(find(said, 'looks.json cannot be read'), 'the sheet does not say that the file cannot be read:\n' + screen(said))
    expect(find(chosen, 'S I G N A L'), 'the room is gone')
    with open(looks_path(work)) as f:
        expect(f.read() == '{"own": [', 'the file that could not be read was written over')
def check_options(work, out):
    """--help says what there is and what there is not is refused; a script's odd clicks are let go as a terminal's are."""
    for words, status, said in ((['--help'], 0, '--exhibit NAME'), (['--exhibt', 'radio'], 2, 'no option --exhibt'), (['--exhibit', 'nothing'], 2, 'no piece nothing'),
                                (['--palette', 'nothing'], 2, 'no palette nothing'), (['--exhibit'], 2, 'needs a value'), (['radio'], 2, 'nothing takes radio')):
        run = subprocess.run([sys.argv[sys.argv.index('--gallery') + 1], *words], capture_output=True, text=True, timeout=patient(60))
        expect(run.returncode == status and said in run.stdout + run.stderr, f'{words}: {run.returncode}: {run.stdout}{run.stderr}')
    expect(os.path.getsize(os.path.join(work, 'after.cells')) > 0, 'nothing was drawn after the clicks')


def check_hang(work, out):
    pass


def check_collection(work, out):
    first, end, sorted_rows = (dump(work, f'collection-{name}') for name in ('first', 'end', 'sorted'))
    expect(find(first, 'NC-000001') and find(first, 'Brass compass'), 'the first accession did not draw')
    expect(find(end, 'NC-100000') and find(end, 'ACC. NO.'), 'End did not reach the last accession with its header')
    expect(find(sorted_rows, 'NC-100000') and find(sorted_rows, 'NC-099999') and not find(sorted_rows, 'NC-000001'),
           'the descending table did not open at its highest accession')


def check_postcard(work, out):
    """Three cards, turned by keys and by a click. Without a terminal that shows pixels the pictures are characters."""
    photo, film, turned, stamp, back, clicked = (dump(work, f'postcard-{name}') for name in ('photo', 'film', 'turned', 'stamp', 'back', 'clicked'))
    for grid, words in ((photo, 'a photograph  1/3'), (film, 'a film  2/3'), (stamp, 'pixel art  3/3'), (back, 'pixel art  3/3'), (clicked, 'a photograph  1/3')):
        expect(find(grid, words), f'the card is not "{words}":\n' + screen(grid))
    for grid, words in ((photo, 'Yours, a cell'), (film, 'Yours, wide awake'), (stamp, 'Yours, unsmoothed')):
        expect(find(grid, words), f'the card is not signed "{words}":\n' + screen(grid))
    side = lambda grid: {at: cell for at, cell in grid.items() if 4 <= at[0] < 60 and 5 <= at[1] < 30}
    colours = lambda grid: {ground for _, _, ground in side(grid).values()}
    expect(len(colours(photo)) > 200, f'the photograph has {len(colours(photo))} colours')
    moved = sum(side(film)[at] != side(turned)[at] for at in side(film))
    expect(moved > 100, f'the film stands still: {moved} cells changed')
    # Pixel art keeps the colours it was drawn in; nothing between two of them.
    expect({0x262c60, 0x227a84, 0xffe082, 0xd63a3e} <= colours(stamp) and len(colours(stamp)) < 30, f'the stamp has {len(colours(stamp))} colours: {[hex(c) for c in colours(stamp)][:12]}')
    expect(side(stamp) == side(back), 'the card before the first is not the last')


def check_dictation(work, out):
    """Letters that arrive: no mark is seen on the reading side while one comes, and the end stays in view."""
    comes, whole, duck, atonce, top, end = (dump(work, f'dictation-{name}') for name in ('comes', 'whole', 'duck', 'atonce', 'top', 'end'))
    edge = next(x for (x, y) in sorted(comes) if find({at: cell for at, cell in comes.items() if at[0] >= x}, 'AS YOU READ IT') is None) - 1
    reading = lambda grid: {at: cell for at, cell in grid.items() if at[0] >= edge}
    writing = lambda grid: {at: cell for at, cell in grid.items() if at[0] < edge}
    expect(find(writing(comes), '**not**') and find(writing(comes), '- [x] salt'), 'the letter does not come with its marks:\n' + screen(comes))
    for grid in (comes, whole, duck, atonce, top, end):
        # The duck's shell has a || of its own.
        for mark in ('**', '~~', '`', '# S', '## A') + (('|',) if grid is not duck and grid is not atonce else ()):
            expect(not find(reading(grid), mark), f'"{mark}" is seen on the reading side:\n' + screen(grid))
    expect(find(reading(comes), 'it is only long.') and not find(reading(comes), 'two chairs'), 'the letter is not on its way:\n' + screen(comes))
    expect(find(reading(whole), 'Bring two chairs.') and find(reading(whole), 'opinion on carrots'), 'the letter did not come to its end:\n' + screen(whole))
    expect(find(duck, 'letter 2/3') and find(reading(duck), 'from a duck') and not find(reading(duck), 'talk to'), 'the second letter does not come:\n' + screen(duck))
    expect(find(reading(atonce), 'fix it before Sunday.') and find(reading(atonce), 'static int ducks(const Pond *pond)'), 'the rest did not come at once:\n' + screen(atonce))
    expect(find(top, 'letter 1/3') and find(reading(top), 'Soup for nine'), 'home does not show the beginning:\n' + screen(top))
    expect(find(reading(end), 'Bring two chairs.'), 'end does not show the end:\n' + screen(end))


def check_player(work, out):
    """argand-play: one exhibit alone. Every one opens and draws, and the sheet is there with a look of its own."""
    for ident in order(HERE):
        grid = dump(work, f'{ident}-alone')
        expect(sum(1 for scalar, _, _ in grid.values() if scalar > 32) > 200, f'{ident} alone shows next to nothing:\n' + screen(grid))
    # A feed knows the size of its very first frame: the journal's line of keys has room here and is there from the start.
    journal = dump(work, 'starwrite-alone')
    expect(find(journal, 'pgup pgdn day') and find(journal, 'ctrl+z undo'), 'the journal leaves its keys out, though they have room:\n' + screen(journal))
    made, sheet, kept = (dump(work, f'player-{i}') for i in range(3))
    expect(find(made, 'S I G N A L') and not find(made, 'L O O K'), 'the exhibit did not open alone:\n' + screen(made))
    expect(find(sheet, '\u276f sextants') and find(sheet, '\u00b7 Tidal'), 'the sheet is not on sextants and Tidal:\n' + screen(sheet))
    expect(0x061118 in grounds(kept) and pieces(kept, 0x1fb00, 0x1fb3b) > 20 and not find(kept, 'L O O K'), 'the exhibit does not have the look chosen')
    expect(looks(work)['exhibits'] == [{'exhibit': 'signal', 'style': 'sextant', 'colors': 'page:tidal'}], 'the look is not kept')


def check_keys(work, out):
    def model(name):
        shown = screen(dump(work, name))
        found = re.search(r'model\s+(\d+) / 12', shown)
        expect(found, f'{name}: the orrery does not say which model it shows:\n{shown}')
        return int(found.group(1))
    said = [model(f'keys-model-{i}') for i in range(5)]
    expect(said == [1, 2, 1, 2, 1], f'a press on n, one on p, the key n and the key p showed the models {said}, not 1, 2, 1, 2, 1')
    expect(model('keys-mouse-beside') == 2, 'the mouse a row above p did not press the piece')
    expect(model('keys-finger') == 1, 'a finger a row above p did not press it')
    expect(model('keys-tab') == 1, 'Tab alone showed another model')
    expect(model('keys-enter') == 2, 'Tab to n and Enter did not show the next model:\n' + screen(dump(work, 'keys-enter')))
    expect(find(dump(work, 'keys-stays'), 'esc hall'), 'the way out went while Tab was in use')
    expect(not find(dump(work, 'keys-away'), 'esc hall'), 'the way out still stands over the piece')
    expect(find(dump(work, 'keys-back'), 'esc hall'), 'a finger on the piece did not bring the way out back')
    hall = dump(work, 'keys-hall')
    expect(find(hall, 'enter') and not find(hall, 'esc hall'), 'a finger on the way out did not leave the piece:\n' + screen(hall))


CHECKS = {name[6:]: f for name, f in globals().items() if name.startswith('check_')}


def order(source):
    with open(os.path.join(source, '..', '..', 'exhibits', 'ORDER')) as f:
        return [line.strip() for line in f if line.strip() and not line.startswith('#')]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--gallery', required=True)
    parser.add_argument('--source', default=HERE)
    parser.add_argument('--test', required=True)
    parser.add_argument('--work')
    parser.add_argument('--keep', action='store_true')
    parser.add_argument('--sanitized', action='store_true', help='the Gallery is built with the sanitizers')
    a = parser.parse_args()
    global SANITIZED
    SANITIZED = 3 if a.sanitized else 1
    gallery = os.path.abspath(a.gallery)
    source = os.path.abspath(a.source)
    work = a.work or tempfile.mkdtemp(prefix=f'gallery-{a.test}-')
    os.makedirs(work, exist_ok=True)
    env = dict(os.environ, ARGAND_KIT_TRACE='1', ARGAND_KIT_ANONYMOUS='1', HOME=work)
    if a.test in ('starwrite', 'starwrite_first'):
        # a fixed date, and a data directory that the room must not use under ARGAND_KIT_ANONYMOUS
        env.update(ARGAND_KIT_TODAY=JOURNAL_TODAY, XDG_DATA_HOME=os.path.join(work, 'decoy'))
        seed_starwrite(work, seeded=a.test == 'starwrite')
    else:
        env.pop('XDG_DATA_HOME', None)
    if a.test in ('look_kept', 'look_unread'):
        seed_looks(work, a.test)
    if a.test == 'logbook_open':
        env['ARGAND_LOG'] = seed_logs(work, source)
    env.pop('ARGAND_OBJ', None)
    env.pop('ARGAND_MIRROR', None)
    if a.test == 'late_own':
        env['ARGAND_OBJ'] = os.path.join(work, 'own.obj')
        with open(env['ARGAND_OBJ'], 'w') as f:
            f.write('v 0 0 0 1 0 0\nv 1 0 0 0 1 0\nv 0 1 0 0 0 1\nv 0 0 1 1 1 0\nf 1 2 3\nf 1 2 4\nf 2 3 4\nf 1 3 4\n')
    runs = []
    if a.test == 'hang':
        for ident in order(source):
            for size_arg in ('72x22', '120x36', '240x70'):
                runs.append([gallery, '--exhibit', ident, '--inside', '--size', size_arg, '--seconds', '2',
                             '--dump', os.path.join(work, f'{ident}-{size_arg}.cells')])
    if a.test == 'player':
        for ident in order(source):
            runs.append([gallery, ident, '--size', '120x36', '--seconds', '3', '--dump', os.path.join(work, f'{ident}-alone.cells')])
        runs.append([gallery, 'signal', '--size', '120x36', '--script', os.path.join(source, 'player.script')])
    elif a.test != 'hang':
        script = os.path.join(source, a.test + '.script')
        size_arg, ident, inside, more = '120x36', None, ['--inside'], []
        # A log of the test's own, copied so that it can grow: never one of the machine the test runs on.
        if os.path.exists(os.path.join(source, a.test + '.log')):
            env['ARGAND_LOG'] = shutil.copy(os.path.join(source, a.test + '.log'), work)
        with open(script) as f:
            for line in f:
                if line.startswith('# size '):
                    size_arg = line.split()[2]
                elif line.startswith('# exhibit '):
                    ident = line.split()[2]
                elif line.startswith('# args '):
                    more = line.split()[2:]
                elif line.strip() == '# hall':
                    inside = []
        if not os.geteuid():
            # Steps about a file that cannot be read are left out for root, who reads every file.
            with open(script) as f:
                steps = re.sub(r'(?ms)^# unless root.*?^# end\n', '', f.read())
            script = os.path.join(work, a.test + '.script')
            with open(script, 'w') as f:
                f.write(steps)
        runs.append([gallery, '--exhibit', ident or a.test, *inside, *more, '--size', size_arg, '--script', script])
    try:
        out = ''
        for command in runs:
            run = subprocess.run(command, cwd=work, env=env, capture_output=True, text=True, timeout=patient(600))
            out += run.stdout + run.stderr
            expect(run.returncode == 0, f'the Gallery exited with {run.returncode}:\n{out}')
            refused = [line for line in (run.stdout + run.stderr).splitlines() if line.startswith('exhibit ')]
            expect(not refused, f'{" ".join(command[1:4])}: the scene refused a command:\n' + '\n'.join(refused[:6]))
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

#!/usr/bin/env python3
"""Windows, texts and edges of the catalog vocabulary: a window without
window-content is a framed panel with its title and text, each of its fields
changes the picture or is refused by name, a second text command changes the
text that is there, and an edge with numbers left over is refused."""
import json
import os
import subprocess
import sys
import tempfile
import unicodedata

runner = sys.argv[1]
work = tempfile.mkdtemp(prefix='catalog-objects-')
failures = 0


def run(commands, time_us=2000000, actions=()):
    """The finished process and the picture: {(x, y): (character, ink, fill)}."""
    document, cells = os.path.join(work, 'doc.json'), os.path.join(work, 'out.cells')
    with open(document, 'w') as f:
        json.dump({'seed': 5, 'commands': [{'op': 'resize', 'width': 120, 'height': 40}] + commands,
                   'actions': [{'timeUs': at, 'command': command} for at, command in actions]}, f)
    if os.path.exists(cells):
        os.remove(cells)
    done = subprocess.run([runner, document, '--time', str(time_us), '--dump', cells], capture_output=True, text=True, timeout=120)
    picture = {}
    if done.returncode == 0:
        with open(cells) as f:
            for line in f:
                x, y, scalar, ink, fill = line.split()
                picture[int(x), int(y)] = (chr(int(scalar)), ink, fill)
    return done, picture


def check(condition, what):
    global failures
    if not condition:
        print('FAILED:', what)
        failures += 1


def drawn(what, commands, **more):
    done, picture = run(commands, **more)
    check(done.returncode == 0 and picture, f'{what} is drawn: {done.stderr.strip()}')
    return picture


def refused(what, commands, *words):
    done, _ = run(commands)
    check(done.returncode != 0 and all(word in done.stderr for word in words), f'{what} is refused, naming {words}: {done.stderr.strip()!r}')


def shows(picture, text):
    """Whether the characters of text stand side by side in a row. Both cells of a wide one carry it."""
    rows, skip = {}, None
    for (x, y), (character, _, _) in sorted(picture.items(), key=lambda cell: (cell[0][1], cell[0][0])):
        if (x, y) == skip:
            continue
        rows[y] = rows.get(y, '') + character
        skip = (x + 1, y) if unicodedata.east_asian_width(character) in 'WF' else None
    return any(text in row for row in rows.values())


sky = drawn('an empty sky', [])
window = {'op': 'window', 'id': 1, 'title': 'Notes', 'text': 'Plain words.\nthird line', 'position': [0, 10, 0], 'width': 40, 'height': 22}

# ---- a window without window-content ----
plain = drawn('a plain window', [window])
check(shows(plain, 'Notes') and shows(plain, 'Plain words.') and shows(plain, 'third line'), 'a plain window shows its title and its text')
wide = drawn('a window with wide characters', [{**window, 'title': 'Notes 日本語', 'text': 'Wide: 漢字 and é'}])
check(shows(wide, '日本語') and shows(wide, '漢字 and é'), 'wide and accented characters of a title and a text are drawn')
small = run([{'op': 'resize', 'width': 60, 'height': 18}, window])
check(small[0].returncode == 0 and small[1], 'a plain window is drawn on a small screen: ' + small[0].stderr.strip())

for name, fields in {'material': {'material': 4}, 'border': {'border': 'double'}, 'padding': {'padding': 4}, 'chromeSize': {'chromeSize': 5},
                     'minColumns': {'minColumns': 60}, 'maxColumns': {'minColumns': 20, 'maxColumns': 24}, 'yaw': {'yaw': 35},
                     'shape': {'shape': 'cloud', 'width': 60, 'height': 34},
                     'polygon': {'shape': 'polygon', 'polygon': [[.5, 0], [1, .5], [.5, 1], [0, .5]], 'width': 70, 'height': 40}}.items():
    check(drawn('a window with ' + name, [{**window, **fields}]) != plain, f'{name} changes the window')
flat = [{'op': 'camera', 'orthographic': True, 'span': 80}]
check(drawn('an orthographic window', flat + [{**window, 'yaw': 25}]) != drawn('its perspective', [{**window, 'yaw': 25}]),
      'an orthographic camera changes the window')

refused('a least width above the greatest', [{**window, 'minColumns': 40, 'maxColumns': 20}], 'minColumns')
refused('a padding wider than the panel', [{**window, 'minColumns': 8, 'padding': 5}], 'padding')
refused('a fade that ends before it starts', [{**window, 'fadeStartRatio': .1}], 'fade')
refused('a material slot that is not there', [{**window, 'material': 16}], 'material')

largest = drawn('a maximized window', [window, {'op': 'window-action', 'id': 1, 'action': 'maximize'}])
check(largest != plain and shows(largest, 'Plain words.'), 'maximize changes the window and keeps its text')
hidden = drawn('a minimized window', [window, {'op': 'window-action', 'id': 1, 'action': 'minimize'}])
check(not shows(hidden, 'Plain words.'), 'minimize takes the window away')
back = drawn('a restored window', [window], actions=[(500000, {'op': 'window-action', 'id': 1, 'action': 'maximize'}),
                                                      (2500000, {'op': 'window-action', 'id': 1, 'action': 'restore'})], time_us=6000000)
check(shows(back, 'Plain words.') and back == drawn('the window left alone', [window], time_us=6000000), 'restore puts the window back')

# ---- a window with generated content ----
generated = [{**window, 'yaw': 20, 'pitch': 10}, {'op': 'window-content', 'id': 1}]
source = drawn('a generated window', generated)
scene = drawn('a generated window in the scene', [{**generated[0], 'sourceGeometry': False}, generated[1]])
check(source != scene and source != sky, 'sourceGeometry: false stands the window in the scene')
check(drawn('it under an orthographic camera', flat + [{**generated[0], 'sourceGeometry': False}, generated[1]]) != scene,
      'the scene camera moves such a window')

# ---- a second text for a live id ----
first = {'op': 'text', 'id': 3, 'text': 'first words', 'x': 10, 'y': 5, 'width': 40, 'effect': 'text/ink-dissolve', 'durationMs': 200,
         'staggerMs': 0, 'jitterMs': 0}
late = 4000000
check(shows(drawn('a text', [first], time_us=late), 'first words'), 'a text settles')
second = drawn('a second text', [first], actions=[(1000000, {'op': 'text', 'id': 3, 'text': 'other words'})], time_us=late)
check(shows(second, 'other words') and not shows(second, 'first words'), 'a second text takes the place of the first')
check(second[10, 5][0] == 'o', 'it keeps the place it had')
begun = drawn('a second text as it begins', [first], actions=[(1000000, {'op': 'text', 'id': 3, 'text': 'other words'})], time_us=1000000)
check(not shows(begun, 'other words') and not shows(begun, 'first words'), 'new words start the run again')
moved = drawn('a moved text', [first], actions=[(3999000, {'op': 'text', 'id': 3, 'y': 9})], time_us=late)
check(shows(moved, 'first words') and moved[10, 9][0] == 'f' and moved[10, 5][0] != 'f', 'another place moves the text without starting it again')
refused('a 25th text', [{**first, 'id': n} for n in range(1, 26)], 'capacity')
full = [{**first, 'id': n, 'y': n} for n in range(1, 25)]
check(shows(drawn('24 texts and a change', full, actions=[(1000000, {'op': 'text', 'id': 7, 'text': 'changed'})], time_us=late), 'changed'),
      'a full set of texts can still be changed')
refused('a second text with another effect that is not there', [first, {'op': 'text', 'id': 3, 'effect': 'text/none'}], 'effect')

# ---- edges ----
edge = {'op': 'widget', 'id': 4, 'kind': 'edge', 'x': 4, 'y': 3, 'width': 40, 'height': 12}
check(drawn('an edge', [{**edge, 'data': [0, 0, 1, 1]}]) != sky, 'an edge is drawn')
refused('an edge with numbers left over', [{**edge, 'data': [0, 0, 1, 1, 2, 0]}], 'data', 'two points')

# ---- electrical arcs ----
# The arc's points reach the weather glue (catalog-electrical), which keeps its own copy for the arc to borrow.
arc = {'op': 'electrical-arc', 'id': 1, 'seed': 7,
       'points': [{'position': [-8, 6, 0], 'parent': -1}, {'position': [0, 10, 0], 'parent': 0}, {'position': [8, 6, 0], 'parent': 1}]}
for at in (120000, 400000):
    before, after = drawn('a sky at %d us' % at, [], time_us=at), drawn('an arc at %d us' % at, [arc], time_us=at)
    check(any(after.get(cell) != shown for cell, shown in before.items()), f'an arc of three points is drawn at {at} us')
first_parent = {**arc, 'points': [{**arc['points'][0], 'parent': 0}] + arc['points'][1:]}
refused('an arc whose first point has a parent', [first_parent], 'topology')

if failures:
    sys.exit(f'{failures} failed')
print('catalog objects ok')

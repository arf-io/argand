"""Write the stream scene documents of examples/scene-json/scenes that carry
generated data (meshes, textures, fonts). Every number in a document is the
example's own data; this only spells it as JSON.

It runs the examples built in the directories check_documents.py lists
(build-asset, build-float and the others) and keeps its scratch files in
build-scenes/. Run it after changing an example a document follows, then
check_documents.py.

usage: write_documents.py
"""
import base64, json, math, colorsys, os, subprocess, sys
from pathlib import Path
REPO = Path(__file__).resolve().parents[2]
SCRATCH = REPO / 'build-scenes'

SCENES = REPO / 'examples' / 'scene-json' / 'scenes'


def knot_obj(around=48, across=8):
    """A (2,3) torus knot tube with a color per vertex, as an OBJ."""
    def center(t):
        r = 2 + math.cos(3 * t)
        return (r * math.cos(2 * t), r * math.sin(2 * t), -math.sin(3 * t))
    lines = []
    for i in range(around):
        t = 2 * math.pi * i / around; c = center(t); n = center(t + 1e-3)
        tangent = [n[k] - c[k] for k in range(3)]
        up = (0, 0, 1)
        side = [tangent[1] * up[2] - tangent[2] * up[1], tangent[2] * up[0] - tangent[0] * up[2],
                tangent[0] * up[1] - tangent[1] * up[0]]
        length = math.sqrt(sum(v * v for v in side)); side = [v / length for v in side]
        lift = [tangent[1] * side[2] - tangent[2] * side[1], tangent[2] * side[0] - tangent[0] * side[2],
                tangent[0] * side[1] - tangent[1] * side[0]]
        length = math.sqrt(sum(v * v for v in lift)); lift = [v / length for v in lift]
        for j in range(across):
            a = 2 * math.pi * j / across
            p = [c[k] + .45 * (math.cos(a) * side[k] + math.sin(a) * lift[k]) for k in range(3)]
            r, g, b = colorsys.hls_to_rgb(i / around, .62, .55)
            lines.append('v %.4f %.4f %.4f %.3f %.3f %.3f' % (p[0], p[2], p[1], r, g, b))
    for i in range(around):
        for j in range(across):
            a = i * across + j; b = i * across + (j + 1) % across
            c = ((i + 1) % around) * across + (j + 1) % across; d = ((i + 1) % around) * across + j
            lines.append('f %d %d %d %d' % (a + 1, b + 1, c + 1, d + 1))
    return '\n'.join(lines) + '\n'


def write(name, doc):
    SCENES.mkdir(parents=True, exist_ok=True)
    (SCENES / name).write_text(json.dumps(doc, indent=1, ensure_ascii=False) + '\n')


def model_view():
    """model_view knot.obj --size 64x30 --draw faces --turn 0.6 --background 0b0f16, at its
    argand_model_view_options starting point, stated as data."""
    obj = knot_obj()
    SCRATCH.mkdir(exist_ok=True)
    (SCRATCH / 'knot.obj').write_text(obj)
    write('model-view-knot.json', {'size': [64, 30], 'timeUs': 900000, 'steps': [
        {'op': 'mesh', 'id': 'knot', 'objBase64': base64.b64encode(obj.encode()).decode()},
        {'op': 'model-view', 'id': 'view', 'mesh': 'knot', 'hitTestable': True, 'draw': 'faces',
         'tint': '#ffffffff', 'azimuth': .7, 'elevation': .35,
         'light': {'direction': [.35, -.5, -.8], 'ambient': .3, 'viewSpace': True},
         'sample': {'mode': 'braille', 'average': 'linear'}, 'background': '#0b0f16', 'turnPerSecond': .6}]})


# ---- prompt-catalog: the shared screen, header, compact prompt and areas ----

def stack(id, parent, columns, rows, pad=(0, 0, 0, 0), vertical=None, grow_columns=False, bounded_rows=True):
    box = {'op': 'box', 'id': id, 'kind': 'stack', 'padding': dict(zip(('left', 'top', 'right', 'bottom'), pad)),
           'item': {'columns': {'min': columns[0], 'max': columns[1], 'bounded': True},
                    'rows': {'min': rows[0], 'max': rows[1], 'bounded': bounded_rows}}}
    if parent: box['parent'] = parent
    if vertical: box['vertical'] = vertical
    if grow_columns: box['item']['growColumns'] = True
    return box

def prompt_screen(w=80, h=24):
    return [{'op': 'panel', 'id': 'screen', 'fill': '#111018'}, stack('layers', 'screen', (w, w), (h, h))]

def prompt_header(w=80):
    return [stack('header', 'layers', (w, w), (1, 1)),
            dict(stack('header-inner', 'header', (0, w - 2), (1, 1), pad=(1, 0, 1, 0), grow_columns=True),
                 paintHook='prompt-header-fill'),
            {'op': 'label', 'id': 'header-label', 'parent': 'header-inner', 'text': 'ARGAND | F1 Help | F6 Reader',
             'foreground': '#bcc3bb', 'tabStop': 4}]

def compact_prompt(paste='each', intensity=.65, w=80, h=24):
    """compact(MARQUEE) in examples/prompt-catalog, mounted bottom 2 rows up and focused."""
    return [stack('prompt-slot', 'layers', (w, w), (0, 0), pad=(0, 0, 0, 2), vertical='end', bounded_rows=False),
            {'op': 'prompt', 'id': 'prompt', 'parent': 'prompt-slot', 'focusable': True, 'hitTestable': True,
             'flow': 'marquee', 'insets': {'left': 2, 'top': 0, 'right': 1, 'bottom': 0},
             'fill': {'color': '#0b121b', 'alpha': .22}, 'fillMix': {'ink': 'tinted'},
             'textInk': {'color': '#e4dacc', 'alpha': 1}, 'selection': {'color': '#43637f', 'alpha': .8},
             'caret': {'shape': 'tint', 'color': '#aaa0a2', 'style': 'prompt-breathe'},
             'minRows': 1, 'maxRows': 8 if 8 < h - 5 else h - 5,
             'labels': [{'text': '>', 'anchor': 'top-left', 'offset': {'x': 0, 'y': 0}, 'maxColumns': 1,
                         'ink': {'color': '#bbd7c5', 'alpha': 1}, 'above': True, 'source': 'text'}],
             'repaintUs': 20000, 'effects': {'enabled': True, 'paste': paste, 'intensity': intensity}},
            {'op': 'focus', 'id': 'prompt'}]

TYPING = [(0, False, 'N'), (80000, False, 'o'), (160000, False, 'c'), (240000, False, 't'),
          (400000, True, 'urne weather'), (700000, False, '!'), (900000, True, ' again')]

def prompt_typing():
    """prompt_catalog typing-embers T: the compact prompt typing on the scene clock."""
    steps = prompt_screen() + compact_prompt('each', .6) + prompt_header()
    for at, paste, text in TYPING:
        steps += [{'advance': at}, {'paste' if paste else 'text': text}]
    write('prompt-typing.json', {'size': [80, 24], 'timeUs': 1500000, 'steps': steps})

INK = '#71c2bc'

def status_area(id, x, y, w, h, border='rounded', none=False, alpha=.4, sx=8, sy=1, fade=500000, gap=300000,
                layout='ordered', ink=INK, padding=1):
    """area_options(area_look(...)) in examples/prompt-catalog."""
    return [stack(id + '-slot', 'layers', (w, w), (h, h), pad=(x, y, 0, 0)),
            {'op': 'status-area', 'id': id, 'parent': id + '-slot', 'focusable': True, 'hitTestable': True,
             'fill': {'color': '#122028', 'alpha': alpha}, 'fillMix': {'ink': 'tinted'}, 'framed': not none,
             'border': {'style': border}, 'borderInk': {'color': ink, 'alpha': .7}, 'padding': padding,
             'layout': layout, 'speedX': sx, 'speedY': sy, 'fadeUs': fade, 'gapUs': gap,
             'text': {'color': ink, 'alpha': 1}, 'actionBorder': {'style': 'rounded'},
             'action': {'fill': {'color': '#27433d', 'alpha': .78}, 'border': {'color': ink, 'alpha': .9},
                        'label': {'color': ink, 'alpha': 1}},
             'actionUsed': {'fill': {'color': '#17262b', 'alpha': .78}, 'border': {'color': ink, 'alpha': .4},
                            'label': {'color': ink, 'alpha': .45}}}]

def status_modes():
    """prompt_catalog status-modes T: seven areas, one message each in every mode."""
    horizontal = 'A horizontal marquee scrolls a message longer than its area'
    stacked = 'Line one\nLine two\nLine three'
    rows = [(1, 2, 'rounded', False, .5, 8, 1, 500000, 'Static message stays put', 'static', 0),
            (41, 2, 'square', False, .4, 8, 1, 500000, horizontal, 'horizontal', 0),
            (1, 7, 'double', False, .6, 8, 2, 500000, stacked, 'vertical', 0),
            (41, 7, 'heavy', False, .3, 8, 1, 800000, 'Fading in and out', 'fade', 2600000),
            (1, 12, 'rounded', True, .7, 8, 1, 500000, 'Pop appears at once', 'pop', 0),
            (41, 12, 'rounded', False, .45, 10, 1, 500000, horizontal, 'horizontal-fade', 2600000),
            (1, 16, 'double', False, .5, 8, 1.5, 300000, stacked, 'vertical-fade', 2600000)]
    steps = prompt_screen() + compact_prompt()
    for i, (x, y, border, none, alpha, sx, sy, fade, text, mode, duration) in enumerate(rows):
        area = status_area(f'area{i}', x, y, 38, 4, border, none, alpha, sx, sy, fade, padding=0)
        area[1]['messages'] = [{'id': 1, 'text': text, 'mode': mode, 'durationUs': duration}]
        steps += area
    steps += prompt_header()
    write('status-modes.json', {'size': [80, 24], 'timeUs': 1500000, 'steps': steps})


# ---- asset-lab: TheDraw lettering and a material on a label ----

def asset_screen(w, h, background):
    return [{'op': 'panel', 'id': 'screen', 'fill': background}, stack('layers', 'screen', (w, w), (h, h))]

def asset_layer(id, x, y):
    """layer() in examples/asset-lab: content at (x, y) keeping its preferred size."""
    return {'op': 'box', 'id': id, 'parent': 'layers', 'kind': 'stack', 'padding': {'left': x, 'top': y},
            'item': {'columns': {'min': 0, 'max': 0}, 'rows': {'min': 0, 'max': 0}}}

def tdf_text():
    """asset_lab tdf ARGAND: the lab's TheDraw font, its lettering as cell art at (2, 2)."""
    asset = REPO / 'build-asset' / 'asset_lab'
    font = SCRATCH / 'lab.tdf'
    subprocess.run([asset, 'write-tdf', font], check=True)
    dump = SCRATCH / 'tdf-size.tsv'
    subprocess.run([asset, 'tdf', 'ARGAND', '--dump', dump], check=True)
    last = dump.read_text().splitlines()[-1].split()
    w, h = int(last[0]) + 1, int(last[1]) + 1
    write('tdf-text.json', {'size': [w, h], 'timeUs': 0, 'steps': asset_screen(w, h, '#0b1528') + [
        {'op': 'tdf-font', 'id': 'lab', 'base64': base64.b64encode(font.read_bytes()).decode()},
        {'op': 'tdf-text', 'id': 'argand', 'font': 'lab', 'text': 'ARGAND'},
        asset_layer('place', 2, 2),
        {'op': 'cell-art', 'id': 'art', 'parent': 'place', 'art': 'argand', 'opacity': 1}]})

def material_label():
    """asset_lab material oklch-hue T: the label "Text" inked by OKLCH channel tracks, the tree ticked
    and published every 100 ms from zero as the example does."""
    fixed = lambda v: {'initial': v, 'minimum': 0, 'maximum': 1, 'periodUs': 1000000, 'seed': 1, 'trig': 'table'}
    channels = [fixed(.76), {'initial': .08, 'minimum': 0, 'maximum': .5, 'periodUs': 1000000, 'seed': 1, 'trig': 'table'},
                {'initial': 190, 'rate': 90, 'minimum': 0, 'maximum': 360, 'periodUs': 1000000, 'boundary': 'loop',
                 'seed': 1, 'trig': 'table'}]
    steps = asset_screen(80, 24, '#101319') + [
        {'op': 'paint', 'id': 'hue', 'kind': 'channels', 'channels': {'space': 'oklch', 'channels': channels}},
        {'op': 'material', 'id': 'text-ink', 'ink': 'hue', 'origin': {'x': 8, 'y': 5},
         'conversion': {'gamut': 'reduce-chroma', 'rounding': 'linear', 'chromaSteps': 16, 'trig': 'table'}},
        asset_layer('place', 8, 5),
        {'op': 'box', 'id': 'sized', 'parent': 'place', 'kind': 'stack',
         'item': {'columns': {'min': 60, 'max': 60, 'bounded': True}, 'rows': {'min': 3, 'max': 3, 'bounded': True}}},
        {'op': 'panel', 'id': 'slot', 'parent': 'sized', 'fill': '#11171e'},
        {'op': 'label', 'id': 'text', 'parent': 'slot', 'text': 'Text', 'foreground': '#71c2bc', 'background': '#11171e',
         'tabStop': 4, 'material': 'text-ink'}]
    for t in range(0, 3000000, 100000):
        steps += [{'advance': t}, {'render': True}]
    write('material-label.json', {'size': [80, 24], 'timeUs': 1250000, 'steps': steps})


def material_stock(name, rule):
    """asset_lab material NAME T: a stock material (the material resource's `stock`) inking a rule's
    travelling glyphs or the label "Text" on a 60 x 3 widget at (8, 5), ticked every 100 ms from zero."""
    steps = asset_screen(80, 24, '#101319') + [
        {'op': 'material', 'id': 'ink', 'stock': name, 'origin': {'x': 8, 'y': 5}},
        asset_layer('place', 8, 5),
        {'op': 'box', 'id': 'sized', 'parent': 'place', 'kind': 'stack',
         'item': {'columns': {'min': 60, 'max': 60, 'bounded': True}, 'rows': {'min': 3, 'max': 3, 'bounded': True}}},
        {'op': 'panel', 'id': 'slot', 'parent': 'sized', 'fill': '#11171e'}]
    if rule:
        steps.append({'op': 'rule', 'id': 'rule', 'parent': 'slot', 'foreground': '#71c2bc', 'background': '#11171e',
                      'pattern': {'glyphs': list('─·_‾-━'), 'stepUs': 150000}, 'material': 'ink'})
    else:
        steps.append({'op': 'label', 'id': 'text', 'parent': 'slot', 'text': 'Text', 'foreground': '#71c2bc',
                      'background': '#11171e', 'tabStop': 4, 'material': 'ink'})
    for t in range(0, 3000000, 100000):
        steps += [{'advance': t}, {'render': True}]
    write(f'material-stock-{name}.json', {'size': [80, 24], 'timeUs': 1250000, 'steps': steps})


# ---- graph-3d: the work graph over its screen ----

WORK = [(1, 'Project', 'Project / Human-centered operations', 'ready', '1b07bf8b234eeafd6ce21970a6d1d48570608f057d449cd553a53fc2180e65d0'),
        (2, 'Session', 'Session: provenance reconciliation', 'ready', 'eafa40ca91cbfb7fdcd2b5a6542a42b06175ec2556a51cd086af27595a3b49a2'),
        (3, 'Turn', 'Turn: inspect the pending requests', 'ready', '63a73ec068795df217078f0d9a7c254e064b5ca9cc76c12af1289feb8bbf42d0'),
        (4, 'Request', 'Request: validate the supplied source records', 'waiting', 'daa4daf91882ef8a43fb9962f01d049b128a98708ff7bcf2a77c889be2c3861c'),
        (5, 'Request', 'Request: reconcile conflicting evidence', 'ready', 'd1c9888ca65ad656374141076394dec159df37a45c036b4761e29c7b72d27a0f'),
        (6, 'Action', 'Action: read explicit evidence', 'ready', 'dacd757bf3bc450f5881609c05b85f4c17aee255bd3d68f86d0095f5a4f29e50'),
        (7, 'Action', 'Action: calculate manifest hashes', 'ready', '9bd50fa056ee28c0aa710dcdb8f07c260e096bd3b2b612a5d9f7e58a8b93f9a9'),
        (8, 'Action', 'Action: report unverified claims', 'ready', 'a1166ce615092faff73c491f38a1ebb0b26b551011efc85ad93fbe89122b7f96')]
WORK_EDGES = [(1, 2), (2, 3), (3, 4), (3, 5), (4, 6), (4, 7), (5, 7), (5, 8)]

def graph_values():
    """Focal length, kind hues and card sizes from the example's own formulas."""
    exe = SCRATCH / 'graph3d_values'
    inc = REPO / 'install' / 'include'
    subprocess.run(['cc', '-std=c99', '-O2', '-I', inc, '-I', REPO / 'examples' / 'graph-3d',
                    REPO / 'tools' / 'scenes' / 'graph3d_values.c', REPO / 'examples' / 'graph-3d' / 'graph3d_art.c',
                    REPO / 'install' / 'lib' / 'libargand_spatial.a', REPO / 'install' / 'lib' / 'libargand.a',
                    '-lm', '-o', exe], check=True)
    out = subprocess.run([exe], input=''.join(f'{k}\t{l}\t{st}\t{sha}\n' for _, k, l, st, sha in WORK),
                         capture_output=True, text=True, check=True).stdout.split('\n')
    return float(out[0]), [(h, int(c), int(r)) for h, c, r in (line.split() for line in out[1:] if line)]

def place_box(id, parent, x, y, w, h):
    return {'op': 'box', 'id': id, 'parent': parent, 'kind': 'stack', 'padding': {'left': x, 'top': y},
            'item': {'columns': {'min': w, 'max': w, 'bounded': True}, 'rows': {'min': h, 'max': h, 'bounded': True}}}

def graph_scene(source=False):
    """graph_3d frame T [--source]: the work graph, stars, header, compact prompt and status line."""
    focal, cards = graph_values()
    scale = focal / 162
    nodes = []
    for i, ((id, kind, label, status, sha), (hue, columns, rows)) in enumerate(zip(WORK, cards)):
        nodes.append({'id': id, 'position': [0, 0, 0],
                      'width': 0 if source else (columns + 4) * 2 / scale, 'height': 0 if source else (rows + 2) * 4 / scale,
                      'from': [(i % 3 - 1) * 38, 18 - (i // 3) * 20, 0],
                      'card': {'padding': {'left': 1, 'top': 1, 'right': 1, 'bottom': 1}, 'minColumns': 22, 'maxColumns': 44,
                               'bordered': True, 'borderColor': hue, 'fill': '#14202a',
                               'rows': [{'text': kind, 'color': hue}, {'text': label, 'color': '#e4dfd2'},
                                        {'text': status, 'color': '#a2c7b5'}, {'text': 'SHA ' + sha, 'color': '#a8a0b4'}]}})
    layout = {'kind': 'packed', 'mode': 'layered', 'axis': 'across', 'packed': {'seed': 2030}} if source else \
             {'kind': 'grid', 'mode': 'layered', 'grid': {'spacing': 30, 'origin': [0, 12, 0], 'seed': 2030}, 'math': 'graph3d-math'}
    graph = {'op': 'graph-scene', 'id': 'graph', 'parent': 'root', 'hitTestable': True, 'nodes': nodes,
             'edges': [{'source': a, 'target': b, 'color': '#5c8f91', 'opacity': .5, 'selectedOpacity': .85, 'tip': .6}
                       for a, b in WORK_EDGES],
             'layout': layout, 'transitionStart': 0, 'transitionUs': 800000, 'easing': 'smoother',
             'view': {'position': [0, 8, 162], 'right': [1, 0, 0], 'up': [0, 1, 0], 'forward': [0, 0, -1],
                      'center': [160, 96], 'focal': focal, 'scale': 1, 'nearPlane': .15, 'farPlane': 500},
             'raster': {'sampling': 'hybrid'}, 'background': '#111018',
             'edgeTag': {'owner': 0x40000000, 'role': 'detail', 'priority': 2, 'sampling': 'braille'}, 'tipSize': .1,
             'underlay': 'graph3d-sky', 'cardClip': {'x': 0, 'y': 1, 'columns': 160, 'rows': 48},
             'focus': {'enabled': True, 'durationUs': 900000, 'easing': 'smoother', 'anchor': [0, 8, 0], 'minDepth': 35,
                       'maxDepth': 10000, 'minCard': {'columns': 22, 'rows': 3}, 'gap': {'columns': 4, 'rows': 2},
                       'rows': 48, 'top': .36},
             'card': {'callback': 'graph3d-cards', 'params': {'source': source}}}
    steps = [{'op': 'box', 'id': 'root', 'kind': 'stack',
              'item': {'columns': {'min': 160, 'max': 160, 'bounded': True}, 'rows': {'min': 52, 'max': 52, 'bounded': True}}},
             graph,
             place_box('band', 'root', 0, 0, 160, 1),
             {'op': 'box', 'id': 'band-inner', 'parent': 'band', 'kind': 'stack', 'padding': {'left': 1, 'right': 1},
              'item': {'columns': {'min': 0, 'max': 158, 'bounded': True}, 'rows': {'min': 1, 'max': 1, 'bounded': True},
                       'growColumns': True}, 'paintHook': 'graph3d-header'},
             {'op': 'label', 'id': 'title', 'parent': 'band-inner', 'text': 'ARGAND | F1 Help | F6 Reader',
              'foreground': '#bcc3bb', 'tabStop': 4},
             place_box('prompt-slot', 'root', 0, 49, 160, 1),
             {'op': 'prompt', 'id': 'prompt', 'parent': 'prompt-slot', 'focusable': True, 'hitTestable': True,
              'flow': 'marquee', 'insets': {'left': 2, 'right': 1}, 'fill': {'color': '#0b121b', 'alpha': .22},
              'fillMix': {'ink': 'tinted'}, 'textInk': {'color': '#e4dacc', 'alpha': 1},
              'selection': {'color': '#43637f', 'alpha': .8},
              'caret': {'shape': 'tint', 'color': '#aaa0a2', 'style': 'graph3d-breathe'}, 'minRows': 1, 'maxRows': 1,
              'labels': [{'text': '>', 'anchor': 'top-left', 'maxColumns': 1, 'ink': {'color': '#bbd7c5', 'alpha': 1}, 'above': True}],
              'repaintUs': 20000},
             place_box('status-slot', 'root', 1, 51, 158, 1),
             {'op': 'status-area', 'id': 'status', 'parent': 'status-slot', 'focusable': True, 'hitTestable': True,
              'text': {'color': '#71c2bc', 'alpha': 1}, 'fillMix': {'ink': 'tinted'}, 'layout': 'ordered', 'speedX': 8,
              'speedY': 1, 'fadeUs': 500000, 'gapUs': 300000,
              'messages': [{'id': 1, 'mode': 'horizontal', 'text': 'CONTEXT GRAPH / click any visible card while the '
                            'inspector is open. Shared actions keep one identity'}]},
             {'op': 'focus', 'id': 'prompt'}, {'advance': 0}, {'render': True}]
    write('graph-3d-source.json' if source else 'graph-3d.json', {'size': [160, 52], 'timeUs': 1200000, 'steps': steps})


# ---- stage-sheet: stage nodes on stock components with the stage hooks ----

STAGE_NODES = ['kind=text x=4 y=2 width=40 height=1 colorAnimation=1 texthex=' + 'Argand stage text'.encode().hex(),
               'kind=box x=2 y=5 width=36 height=5 style=1 hueSpeed=40 texthex=' + 'Stage box'.encode().hex(),
               'kind=rule x=2 y=12 width=50 height=1 style=3 colorAnimation=1']
RULE_SETS = ["────", "━━━━", "════", "·⋅∙·", "⠁⠈⠐⠂", "▁▂▃▂", "››› ", "▀▄▀▄", "╴ ╶ ", "╱╲╱╲", " ∙•∙", "○·○·"]

def stage_field(line, key, default):
    for word in line.split():
        k, _, v = word.partition('=')
        if k == key: return v
    return default

def stage_sheet():
    """stage_sheet --nodes FILE --time T: each node mounted as the example's mount() does, hooked by its formulas."""
    nodes = SCRATCH / 'stage-nodes.txt'
    nodes.write_text('\n'.join(STAGE_NODES) + '\n')
    steps = [{'op': 'panel', 'id': 'screen', 'fill': '#101319'}, stack('stage', 'screen', (80, 80), (24, 24))]
    def at(id, parent, x, y, w, h):
        return {'op': 'box', 'id': id, 'parent': parent, 'kind': 'stack', 'padding': {'left': max(x, 0), 'top': max(y, 0)},
                'item': {'columns': {'min': w, 'max': w, 'bounded': True}, 'rows': {'min': h, 'max': h, 'bounded': True}},
                'offset': [min(x, 0), min(y, 0)]}
    def hook(line, role, dx=0, dy=0, recolor=True, **extra):
        return {'callback': 'stage-ink' if recolor else 'stage-blend', 'params': dict(node=line, role=role, dx=dx, dy=dy, **extra)}
    for i, line in enumerate(STAGE_NODES):
        kind = stage_field(line, 'kind', 'text')
        x, y = int(stage_field(line, 'x', 0)), int(stage_field(line, 'y', 0))
        w, h = int(stage_field(line, 'width', 1)), int(stage_field(line, 'height', 1))
        fg = '#%06x' % int(stage_field(line, 'fg', 0xe2d9c9))
        text = bytes.fromhex(stage_field(line, 'texthex', '')).decode()
        n = f'n{i}'
        steps += [at(n + '-at', 'stage', x, y, w, h),
                  {'op': 'panel', 'id': n + '-slot', 'parent': n + '-at', 'paintHook': hook(line, 'fill', recolor=False)},
                  {'op': 'box', 'id': n + '-body', 'parent': n + '-slot', 'kind': 'stack',
                   'item': {'columns': {'min': w, 'max': w, 'bounded': True}, 'rows': {'min': h, 'max': h, 'bounded': True}}}]
        def label(tag, lx, ly, lw, lh):
            return [at(f'{n}-{tag}-at', n + '-body', lx, ly, lw, lh),
                    {'op': 'label', 'id': f'{n}-{tag}', 'parent': f'{n}-{tag}-at', 'text': text, 'width': {'ambiguous': 1, 'emoji': 1},
                     'wrap': 'cluster', 'direction': 'ltr', 'tabStop': 4, 'foreground': fg, 'paintHook': hook(line, 'text', lx, ly)}]
        if kind == 'text': steps += label('text', 0, 0, w, h)
        elif kind == 'box':
            style = ['rounded', 'square', 'double', 'heavy'][int(stage_field(line, 'style', 0)) % 4]
            steps += [at(n + '-frame-at', n + '-body', 0, 0, w, h),
                      {'op': 'panel', 'id': n + '-frame', 'parent': n + '-frame-at', 'framed': True, 'border': {'foreground': fg},
                       'glyphs': {'style': style}, 'paintHook': hook(line, 'border')}]
            steps += label('text', 2, 0, w - 2, h)
        elif kind == 'rule':
            glyphs = list(RULE_SETS[int(stage_field(line, 'style', 0)) % 12])
            steps += [at(n + '-rule-at', n + '-body', 0, 0, w, 1),
                      {'op': 'rule', 'id': n + '-rule', 'parent': n + '-rule-at', 'foreground': fg,
                       'pattern': {'glyphs': glyphs, 'stepUs': 150000, 'backward': True}, 'paintHook': hook(line, 'rule', vertical=False)}]
    write('stage-sheet.json', {'size': [80, 24], 'timeUs': 1200000, 'steps': steps})


# ---- window-catalog: a window transition over the backdrop, with glass dock tabs ----

def ansi_fill(w, h, glyph, fg, bg):
    """Cell art as one ANSI string: 24-bit SGR then a run of glyphs per row."""
    sgr = '\x1b[38;2;%d;%d;%d;48;2;%d;%d;%dm' % (fg >> 16, fg >> 8 & 255, fg & 255, bg >> 16, bg >> 8 & 255, bg & 255)
    return '\n'.join(sgr + glyph * w for _ in range(h))

def window_texture():
    """paint_texture() in examples/window-catalog."""
    cells = []
    for y in range(10):
        for x in range(24):
            top, low, left, right = y == 0, y == 9, x == 0, x == 23
            if (top or low) and (left or right): g = (0x250c if left else 0x2510) if top else (0x2514 if left else 0x2518)
            elif top or low: g = 0x2500
            elif left or right: g = 0x2502
            elif (x + 2 * y) % 7 == 0: g = 32
            else: g = 65 + (x * 7 + y * 3) % 26
            fg = ((200 + x * 5 % 56) << 16) | ((180 + y * 9 % 76) << 8) | (150 + x * y % 100)
            bg = ((32 + x * 4) << 16) | ((48 + y * 6) << 8) | (64 + (x + y) * 3)
            cells.append([g, fg, bg])
    return cells

def window_transition(name='lamp-genie', source=False, enter=True, scene='axis'):
    """window_catalog transition NAME native enter T [axis]: one 30 x 14 window over the backdrop on an
    80 x 30 screen, its mesh placed and shaded by the catalogue's formulas, and a glass dock tab."""
    mesh = {'source': 'texture', 'region': {'x': 0, 'y': 0, 'columns': 24, 'rows': 10},
            'viewport': {'x': 0, 'y': 0, 'columns': 80, 'rows': 30}, 'columns': 8 if source else 12, 'rows': 12 if source else 8,
            'formula': {'callback': 'window-transition',
                        'params': {'transition': name, 'source': source, 'enter': enter, 'scene': scene, 'window': 'moving'}},
            'owner': 1}
    steps = [stack('screen', None, (80, 80), (30, 30)),
             {'op': 'art', 'id': 'backdrop', 'ansi': ansi_fill(80, 30, '\u2580', 0x101319, 0x101319)},
             {'op': 'cell-art', 'id': 'backdrop-art', 'parent': 'screen', 'art': 'backdrop'},
             {'op': 'frame', 'id': 'texture', 'size': {'columns': 24, 'rows': 10}, 'cells': window_texture()},
             {'op': 'panel-mesh', 'id': 'window', 'parent': 'screen', 'meshes': [mesh], 'depth': True, 'depthTolerance': .001,
              'clock': {'expression': {'time': 'us'}}},
             place_box('dock', 'screen', 2, 28, 18, 2),
             {'op': 'shade', 'id': 'dock-glass', 'parent': 'dock',
              'shade': {'callback': 'window-glass', 'params': {'color': 0x1b2830, 'alpha': .95, 'lines': ['', 'F6: full reader'],
                                                               'ink': [0xbad9cd, 0x8ba5b0], 'indent': 1}}}]
    write(f'window-{name}.json', {'size': [80, 30], 'timeUs': 500000, 'steps': steps})


def window_transition_field(name, geometry, phase, scene=None):
    """window_catalog transition NAME GEOMETRY PHASE T [posed]: the same screen with the panel-mesh op's own
    `transition` field (the SDK's stock window transitions) instead of the callback. Without a scene the
    stock camera and pose are the example's axis scene; posed gives the example's camera and window pose."""
    options = {'geometry': geometry, 'phase': phase}
    if scene == 'posed':
        options.update(position=[6, 2, -4], yaw=25, pitch=-10, roll=5, camera={'position': [0, 12, 48], 'pitch': -9})
    mesh = {'source': 'texture', 'region': {'x': 0, 'y': 0, 'columns': 24, 'rows': 10},
            'viewport': {'x': 0, 'y': 0, 'columns': 80, 'rows': 30}, 'transition': name, 'transitionOptions': options, 'owner': 1}
    steps = [stack('screen', None, (80, 80), (30, 30)),
             {'op': 'art', 'id': 'backdrop', 'ansi': ansi_fill(80, 30, '\u2580', 0x101319, 0x101319)},
             {'op': 'cell-art', 'id': 'backdrop-art', 'parent': 'screen', 'art': 'backdrop'},
             {'op': 'frame', 'id': 'texture', 'size': {'columns': 24, 'rows': 10}, 'cells': window_texture()},
             {'op': 'panel-mesh', 'id': 'window', 'parent': 'screen', 'meshes': [mesh], 'depth': True, 'depthTolerance': .001,
              'clock': {'expression': {'time': 'us'}}},
             place_box('dock', 'screen', 2, 28, 18, 2),
             {'op': 'shade', 'id': 'dock-glass', 'parent': 'dock',
              'glass': {'color': 0x1b2830, 'alpha': .95, 'lines': ['', 'F6: full reader'], 'ink': [0xbad9cd, 0x8ba5b0], 'indent': 1}}]
    write(f'window-{name}-{geometry}{"-" + scene if scene else ""}.json', {'size': [80, 30], 'timeUs': 500000, 'steps': steps})


def window_background(style, sampling=None):
    """window_catalog background STYLE T [SAMPLING]: the SDK's stock window background as a shade over a
    100 x 40 screen; warp is the backdrop op's window background with its starfield, under the
    example's camera."""
    if style == 'warp':
        steps = [{'op': 'backdrop', 'id': 'sky', 'windowBackground': 'warp',
                  'view': {'background': 0x101319, 'camera': {'pose': {'position': [0, 10, 48], 'pitch': -8}},
                           'fovDegrees': 65, 'nearDepth': .15, 'farDepth': 500}}]
    else:
        element = {'op': 'shade', 'id': 'background', 'background': style, 'repaintUs': 33000}
        if sampling: element['backgroundOptions'] = {'sampling': sampling}
        steps = [element]
    write(f'window-background-{style}{"-" + sampling if sampling else ""}.json', {'size': [100, 40], 'timeUs': 1200000, 'steps': steps})


# ---- camera-sky: a starfield backdrop, still and in flight ----

def sky_layers(stars=150, far=150, viewport=(160, 48), fov=65):
    """camera_sky_scene() layers for the solid environment with the default starfield."""
    params = {'sky': 'stars', 'style': 'solid', 'background': 0x111018, 'seed': 2030, 'stars': stars, 'starFar': far,
              'fov': fov, 'viewport': list(viewport)}
    return [{'kind': 'field', 'field': {'formula': {'callback': 'camera-sky-field', 'params': dict(params, layer=0)},
                                        'grid': 'samples', 'sampling': 'hybrid', 'average': 'srgb'}},
            {'kind': 'stars', 'stars': {'formula': {'callback': 'camera-sky-stars', 'params': dict(params, layer=1)},
                                        'source': 'lattice', 'cellSize': 50, 'radius': far, 'perCell': 1 + stars // 125,
                                        'maxExtent': 8, 'cull': 'cube', 'output': 'dots',
                                        'tag': {'owner': 0x10000000, 'role': 'detail', 'priority': 2, 'sampling': 'braille'}}}]

def sky_view(camera, fov=65, near=.15, far=500):
    return {'background': '#111018', 'camera': camera, 'fovDegrees': fov, 'nearDepth': near, 'farDepth': far,
            'raster': {'layers': 6, 'keptLayers': 3, 'depthScale': 1024, 'mergeDepth': 2}}

def sky_stars():
    """camera_sky sky stars --time T: the solid environment and the default starfield."""
    write('sky-stars.json', {'size': [160, 52], 'timeUs': 1000000, 'steps': [
        {'op': 'backdrop', 'id': 'sky', 'layers': sky_layers(),
         'view': sky_view({'pose': {'position': [0, 10, 48], 'pitch': -8}})}]})

def sky_flight():
    """camera_sky sky stars --flight banked --time T: the same sky from the Oblique Flight banked plan,
    its 70 degree lens, sampled at the scene time."""
    plan = {'kind': 'steps', 'origin': {'position': [0, 0, 0], 'yaw': -18, 'pitch': 8, 'roll': 12},
            'lookPitchMin': -90, 'lookPitchMax': 90,
            'steps': [{'kind': 'turn', 'durationUs': 18000000, 'speed': 9, 'degrees': -90, 'bank': 32, 'coordinated': True}]}
    write('sky-flight.json', {'size': [160, 52], 'timeUs': 6000000, 'steps': [
        {'op': 'backdrop', 'id': 'sky', 'layers': sky_layers(fov=70),
         'view': sky_view({'flight': plan}, fov=70, near=.1, far=1000), 'clock': {'expression': {'time': 'us'}}}]})


BANKED = {'kind': 'steps', 'origin': {'position': [0, 0, 0], 'yaw': -18, 'pitch': 8, 'roll': 12},
          'lookPitchMin': -90, 'lookPitchMax': 90,
          'steps': [{'kind': 'turn', 'durationUs': 18000000, 'speed': 9, 'degrees': -90, 'bank': 32, 'coordinated': True}]}

# camera_sky's aerobatic recipe: combined manoeuvres on a repeating plan. A pass turns 120 - 30 + 47 = 137
# degrees and ends level, so every pass heads somewhere new (a pass of 180 would fly back over the last).
AEROBATIC = {'kind': 'steps', 'repeat': True, 'origin': {'position': [0, 0, 0], 'yaw': 0, 'pitch': 0, 'roll': 0},
             'steps': [{'kind': 'turn', 'durationUs': 8000000, 'speed': 10, 'degrees': 120, 'pitch': 20, 'roll': 720,
                        'bank': 30, 'coordinated': True},
                       {'kind': 'roll', 'durationUs': 4000000, 'speed': 12, 'degrees': 360, 'yaw': -30},
                       {'kind': 'cruise', 'durationUs': 6000000, 'speed': 10, 'pitch': 360},
                       {'kind': 'dive', 'durationUs': 6000000, 'speed': 10, 'degrees': 20, 'yaw': 47, 'bank': 30,
                        'coordinated': True}]}

def sky_stock(name, field, stars=None, sampling=None, flight=None):
    """camera_sky sky NAME [--sampling S] [--flight banked|aerobatic]: the SDK's stock sky (<argand/sky.h>) as
    the backdrop layers' own `sky` fields: a field, and the study or source starfield, under a fixed camera or
    flying the plan given."""
    f = {'sky': field}
    if sampling: f['skyOptions'] = {'sampling': sampling}
    layers = [{'kind': 'field', 'field': f}]
    if stars: layers.append({'kind': 'stars', 'stars': {'sky': stars, **({'skyOptions': {'viewport': {'columns': 160, 'rows': 48}}}
                                                                         if stars == 'study' else {})}})
    camera = {'flight': flight, 'exposureUs': 100000} if flight else {'pose': {'position': [0, 10, 48], 'pitch': -8}}
    view = sky_view(camera, fov=70, near=.1, far=1000) if flight else sky_view(camera)
    if stars != 'study': del view['raster']
    element = {'op': 'backdrop', 'id': 'sky', 'layers': layers, 'view': view}
    if flight: element['clock'] = {'expression': {'time': 'us'}}
    write(name, {'size': [160, 52], 'timeUs': 1000000, 'steps': [element]})

def sky_application(style, sampling, scene):
    """camera_sky sky app-STYLE --app-sampling S --app-scene SCENE: the SDK's window background, a blank cell
    drawn as the sky's cell grid draws it. The warp flies the warp's starfield on the backdrop op; every other
    style is the shade op's background."""
    options = {'sampling': sampling, 'cellInk': 'match'}
    if scene == 'observatory': options['variant'] = 'observatory'
    element = ({'op': 'backdrop', 'id': 'sky', 'windowBackground': style, 'windowBackgroundOptions': options,
                'view': {'background': '#101319', 'camera': {'pose': {'position': [0, 0, 62]}}, 'fovDegrees': 67,
                         'nearDepth': .1, 'farDepth': 100000}} if style == 'warp' else
               {'op': 'shade', 'id': 'sky', 'background': style, 'backgroundOptions': options, 'repaintUs': 33000})
    write(f'sky-app-{style}-{sampling}-{scene}.json', {'size': [160, 52], 'timeUs': 1200000, 'steps': [element]})


# ---- stage-sheet: the SDK's stage backgrounds and colour reductions ----

# Each is stage_sheet --size 80x24 kind=scene with these s.<field> values.
STAGE_BACKGROUNDS = {
    'plasma': {'s.events': '20:10:0:1000:0:5;60:15:100:500:0:9'},
    'aurora-braille': {'s.pattern': 8, 's.pixelMode': 3},
    'chevrons-cells-ansi16': {'s.pattern': 10, 's.pixelMode': 0, 's.quantize': 1},
    'diamond-novas-xterm256': {'s.pattern': 11, 's.pixelMode': 2, 's.quantize': 2, 's.novaChance': 900, 's.novaCycleMs': 1200,
                               's.novaDurationMs': 900},
}
PATTERN_KINDS = ['solid', 'linear', 'diagonal', 'wave', 'rotating-linear', 'plasma', 'concentric', 'moire', 'aurora',
                 'interference', 'chevrons', 'diamond']

def stage_background(name):
    """stage_sheet --size 80x24 kind=scene s.FIELD=V ...: the backdrop's stock `stage` with its `stageOptions`, under
    a `color-reduction` element when the scene quantizes."""
    fields = STAGE_BACKGROUNDS[name]
    options = {}
    if 's.pixelMode' in fields: options['grid'] = ['cells', 'halves', 'vertical-halves', 'braille'][fields['s.pixelMode']]
    for key, member in (('s.novaChance', 'novaChance'), ('s.novaCycleMs', 'novaCycleMs'), ('s.novaDurationMs', 'novaDurationMs')):
        if key in fields: options[member] = fields[key]
    if 's.events' in fields:
        options['impulses'] = [{'x': float(x), 'y': float(y), 'atMs': int(at), 'strength': int(strength),
                                'kind': 'nova' if int(kind) else 'ripple', 'id': int(id)}
                               for x, y, at, strength, kind, id in (e.split(':') for e in fields['s.events'].split(';'))]
    element = {'op': 'backdrop', 'id': 'background', 'parent': 'stage', 'stage': PATTERN_KINDS[fields.get('s.pattern', 5)],
               'view': {'background': '#101319'}, 'frameUs': 1000}
    if options: element['stageOptions'] = options
    steps = [{'op': 'panel', 'id': 'screen', 'fill': '#101319'}, stack('stage', 'screen', (80, 80), (24, 24)), element]
    if fields.get('s.quantize'):
        steps.append({'op': 'color-reduction', 'id': 'reduction', 'parent': 'stage',
                      'reduction': ['ansi16', 'xterm256'][fields['s.quantize'] - 1]})
    write(f'stage-background-{name}.json', {'size': [80, 24], 'timeUs': 1300000, 'steps': steps})


# ---- weather-catalog: identities in the catalogue study, with its chrome ----

ANCHOR = [-0.2430007859470365, 8.97469229831892, -1.3309475280092349]
BURST = [-6, 17, 0]
STUDY_CAMERA = {'position': [24, 16, 36], 'yaw': -33, 'pitch': -12, 'roll': 0, 'fov': 67, 'near': .15, 'far': 500}
FIELD_CAMERA = {'position': [0, 10, 48], 'yaw': 0, 'pitch': -8, 'roll': 0, 'fov': 65, 'near': .15, 'far': 500}

def weather(name, identity, emitter, camera, w=100, h=40, stock=False):
    """weather_catalog IDENTITY --time S: the study's environment, the identity's weather and painters in a
    layer view, the study prompt and header over it (examples/weather-catalog/chrome.c). With stock, the
    weather is the layer view's own `weather` (or `surfaceField`) item, the SDK's stock by name; the
    environment stays the example's."""
    params = {'identity': identity, 'camera': camera, 'emitter': emitter, 'orientation': [0, 0, 0],
              'sceneSeed': 2030, 'background': 0x111018, 'stars': 150}
    formula = lambda cb: {'formula': {'callback': cb, 'params': params}}
    draws, paints = [formula('weather-environment'), formula('weather-samples')], [formula('weather-paint')]
    if stock:
        kind, sdk = identity.split('/')
        if kind == 'weather':
            item = {'weather': sdk, 'weatherOptions': {'camera': camera}}
            draws, paints = [formula('weather-environment'), item], [item]
        else:
            draws, paints = [formula('weather-environment')], [{'surfaceField': sdk, 'surfaceFieldOptions': {'x': 50, 'y': 20}}]
    steps = [{'op': 'panel', 'id': 'screen', 'fill': '#111018'}, stack('layers', 'screen', (w, w), (h, h)),
             {'op': 'layer-view', 'id': 'weather', 'parent': 'layers', 'raster': {'sampling': 'hybrid'}, 'background': '#111018',
              'draws': draws, 'paints': paints, 'skipSpaces': True},
             stack('prompt-slot', 'layers', (w, w), (0, 0), pad=(0, 0, 0, 2), vertical='end', bounded_rows=False),
             {'op': 'prompt', 'id': 'prompt', 'parent': 'prompt-slot', 'focusable': True, 'hitTestable': True,
              'flow': 'marquee', 'insets': {'left': 2, 'right': 1}, 'fill': {'color': '#0b121b', 'alpha': .22},
              'fillMix': {'ink': 'tinted'}, 'textInk': {'color': '#e4dacc', 'alpha': 1},
              'selection': {'color': '#43637f', 'alpha': .8},
              'caret': {'shape': 'tint', 'color': '#aaa0a2', 'style': 'weather-breathe'},
              'minRows': 1, 'maxRows': 8 if 8 < h - 5 else h - 5,
              'labels': [{'text': '>', 'anchor': 'top-left', 'maxColumns': 1, 'ink': {'color': '#bbd7c5', 'alpha': 1}, 'above': True}],
              'repaintUs': 20000},
             {'op': 'focus', 'id': 'prompt'}, {'advance': 0}, {'render': True},
             stack('header', 'layers', (w, w), (1, 1)),
             dict(stack('header-bar', 'header', (w, w), (1, 1)),
                  paintHook={'callback': 'weather-header', 'params': {'columns': w}})]
    write(name, {'size': [w, h], 'timeUs': 1200000, 'steps': steps})


# ---- surface-flow-float: simulation scenes as data, under the example's chrome ----

SFF = Path(os.environ.get('SURFACE_FLOW_FLOAT', REPO / 'build-float' / 'surface_flow_float'))

def float_scene(scene='float', w=160, h=52):
    """surface_flow_float SCENE --time US: the simulation-view element is the
    example's own options record (--element), all data but the named
    formulas of examples/scene-json/streams/float.c; the chrome is
    examples/surface-flow-float/chrome.c's, in its mount order."""
    out = SCRATCH / f'sff-element-{scene}.json'
    out.parent.mkdir(exist_ok=True)
    subprocess.run([SFF, scene, '--size', f'{w}x{h}', '--element', out], check=True)
    data = json.loads(out.read_text())
    chrome, element = data['chrome'], data['element']
    background = element['background']
    steps = [{'op': 'panel', 'id': 'screen', 'fill': background}, stack('layers', 'screen', (w, w), (h, h)),
             dict(element, id='simulation', parent='layers')]
    cam = element['camera']
    if 'nodeLabel' in chrome:
        params = {'label': chrome['nodeLabel'], 'color': chrome['nodeColor'], 'path': chrome['path'],
                  'speed': chrome['pathSpeed'], 'columns': w, 'rows': h,
                  'camera': {k: cam[k] for k in ('position', 'yaw', 'pitch', 'roll', 'fov', 'span', 'orthographic', 'columns', 'rows')}}
        steps += [stack('card-slot', 'layers', (w, w), (h, h)),
                  dict(stack('card', 'card-slot', (w, w), (h, h)), paintHook={'callback': 'float-node-card', 'params': params})]
    if chrome['prompt']:
        steps += [stack('prompt-slot', 'layers', (w, w), (0, 0), pad=(0, 0, 0, 2), vertical='end', bounded_rows=False),
                  {'op': 'prompt', 'id': 'prompt', 'parent': 'prompt-slot', 'focusable': True, 'hitTestable': True,
                   'flow': 'marquee', 'insets': {'left': 2, 'top': 0, 'right': 1, 'bottom': 0},
                   'fill': {'color': '#0b121b', 'alpha': .22}, 'fillMix': {'ink': 'tinted'},
                   'textInk': {'color': '#e4dacc', 'alpha': 1}, 'selection': {'color': '#43637f', 'alpha': .8},
                   'caret': {'shape': 'tint', 'color': '#aaa0a2', 'style': 'float-breathe'},
                   'minRows': 1, 'maxRows': 8 if 8 < h - 5 else h - 5,
                   'labels': [{'text': '>', 'anchor': 'top-left', 'maxColumns': 1,
                               'ink': {'color': '#bbd7c5', 'alpha': 1}, 'above': True}],
                   'repaintUs': 20000},
                  {'op': 'focus', 'id': 'prompt'}]
    if 'status' in chrome:
        area = status_area('status', 1, h - 1, w - 2, 1, none=True, alpha=0, ink=chrome['statusColor'], padding=0)
        area[1]['messages'] = [{'id': 1, 'text': chrome['status'], 'mode': 'horizontal'}]
        steps += area
    if chrome['header']:
        steps += [stack('header', 'layers', (w, w), (1, 1)),
                  dict(stack('header-bar', 'header', (w, w), (1, 1)),
                       paintHook={'callback': 'float-header', 'params': {'columns': w, 'rows': h}})]
    write(f'surface-{scene}.json', {'size': [w, h], 'timeUs': 1500000, 'steps': steps})


# ---- prompt-catalog's first-prompt surfaces: the SDK's stock prompt materials ----

FIRST_TYPING = [(0, False, ' '), (120000, False, 'a'), (240000, False, 'n'), (360000, False, 'd'),
                (700000, True, ' more light'), (1500000, False, '!')]

def prompt_look(look, typed=False, w=96, h=40):
    """prompt_catalog first-LOOK (or first-typed-LOOK) T: a stock prompt material (the prompt op's `look`)
    drawn by a prompt surface over the whole 96 x 40 screen, its text drafted with the caret at its end;
    typed, the first-prompt keys follow on the scene clock."""
    steps = prompt_screen(w, h) + [stack('look-slot', 'layers', (w, w), (h, h)),
                                   {'op': 'prompt', 'id': 'prompt', 'parent': 'look-slot', 'look': look}]
    if typed:
        steps += [{'op': 'focus', 'id': 'prompt'}, {'render': True}]
        for at, paste, text in FIRST_TYPING:
            steps += [{'advance': at}, {'paste' if paste else 'text': text}]
    write(f'prompt-look-{look}{"-typed" if typed else ""}.json', {'size': [w, h], 'timeUs': 1600000, 'steps': steps})


def simulation_resume():
    """The surface scene redefined mid-run: at 2 s its left leaves (emitter
    1) are removed, their deposits staying, and a leaf emitter is added, so the
    final element alone does not say what happened before."""
    doc = json.loads((SCENES / 'surface-surface.json').read_text())
    element = next(s for s in doc['steps'] if s.get('op') == 'simulation-view')
    later = dict(element, emitters=[e for e in element['emitters'] if e['id'] != 1] +
                 [dict(element['emitters'][0], id=7, startUs=2000000, position=[-2, 10, 2])])
    steps = doc['steps'] + [{'advance': 2000000}, later]
    out = REPO / 'examples' / 'scene-json' / 'resume'
    (out / 'simulation-full.json').write_text(json.dumps({'size': doc['size'], 'timeUs': 3000000, 'steps': steps}, indent=1) + '\n')


if __name__ == '__main__':
    SCRATCH.mkdir(exist_ok=True)
    model_view()
    tdf_text()
    material_label()
    for name, rule in (('pattern-plasma', True), ('pattern-aurora', True), ('pattern-chevrons', True),
                       ('oklch-breathe', False), ('gradient', False)):
        material_stock(name, rule)
    graph_scene()
    graph_scene(True)
    stage_sheet()
    for name in STAGE_BACKGROUNDS: stage_background(name)
    window_transition()
    window_transition_field('vortex-fold', 'native', 'enter')
    window_transition_field('portal-fold', 'source', 'exit', 'posed')
    window_background('aurora', 'braille')
    window_background('plasma')
    window_background('warp')
    sky_stars()
    sky_flight()
    sky_stock('sky-stars-stock.json', 'solid', stars='study')
    sky_stock('sky-caustic-braille-stock.json', 'caustic', sampling='braille')
    sky_stock('sky-source-flight-stock.json', 'solid', stars='source', flight=BANKED)
    sky_stock('sky-source-aerobatic-stock.json', 'solid', stars='source', flight=AEROBATIC)
    sky_application('warp', 'cell', 'observatory')
    sky_application('aurora', 'braille', 'windows')
    weather('weather-rain-threads.json', 'weather/rain-threads', ANCHOR, STUDY_CAMERA)
    weather('weather-snowglobe.json', 'weather/snowglobe', BURST, STUDY_CAMERA)
    for scene in ('float', 'surface', 'flow', 'waterfall', 'channel', 'thickness', 'foam'): float_scene(scene)
    simulation_resume()
    weather('surface-field-silk-tide.json', 'surface-field/silk-tide', ANCHOR, FIELD_CAMERA)
    weather('weather-chrysanthemum-stock.json', 'weather/chrysanthemum', BURST, STUDY_CAMERA, stock=True)
    weather('weather-pressure-shell-stock.json', 'weather/pressure-shell', ANCHOR, STUDY_CAMERA, stock=True)
    weather('weather-snowglobe-stock.json', 'weather/snowglobe', BURST, STUDY_CAMERA, stock=True)
    weather('surface-field-opal-fronts-stock.json', 'surface-field/opal-fronts', ANCHOR, FIELD_CAMERA, stock=True)
    prompt_typing()
    status_modes()
    for look in ('nebula', 'small-pocket', 'braille-field'): prompt_look(look)
    prompt_look('chromatic-type', typed=True)

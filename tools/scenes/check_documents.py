"""Check that the JSON scene documents of examples/scene-json render the same
cells as the C examples they describe.

Widgets: each document in examples/scene-json/widgets/ (19 widget kinds, a
default and an active state) rendered by the scene-json runner against
widget_sheet KIND STATE.

Streams: for each row of STREAMS, a document of examples/scene-json/scenes/
and the C example invocation it describes, run at three times each.

Cells are compared field by field (x, y, scalar, foreground, background);
examples separate the fields by spaces, the runner by tabs. Results go to
build-scenes/check-documents.json; the exit status is nonzero when any
frame differs.

The examples are expected in build-widgets, build-text, build-model,
build-prompt, build-asset, build-graph3d, build-stage, build-window,
build-sky, build-weather and build-float, and the runners in build-scene,
each configured against an installed SDK in install/. --build configures
and builds all of them (after cmake --install build --prefix install).

usage: check_documents.py [--build] [--streams-only | --widgets-only] [NAME...]

ARGAND_DOCUMENTS_OUT, SCENE_JSON and WIDGET_SHEET name the output folder and the
two programs when they are not in their usual places.
"""
import json, os, subprocess, sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).parent))
from write_documents import STAGE_BACKGROUNDS
OUT = Path(os.environ.get('ARGAND_DOCUMENTS_OUT', REPO / 'build-scenes'))
RUNNER = Path(os.environ.get('SCENE_JSON', REPO / 'build-scene' / 'scene_json'))
KINDS = ['text', 'box', 'rule', 'button', 'item', 'cursor', 'progress', 'meter', 'bars', 'pie', 'donut',
         'scatter', 'line', 'digits', 'edge', 'checkbox', 'radio', 'select', 'scrollbar']
BUILDS = {'widget-sheet': 'build-widgets', 'text-transitions': 'build-text', 'model-view': 'build-model',
          'prompt-catalog': 'build-prompt', 'asset-lab': 'build-asset', 'graph-3d': 'build-graph3d',
          'stage-sheet': 'build-stage', 'window-catalog': 'build-window', 'camera-sky': 'build-sky',
          'weather-catalog': 'build-weather', 'surface-flow-float': 'build-float', 'scene-json': 'build-scene'}


def build():
    for name, directory in BUILDS.items():
        for step in (['cmake', '-S', f'examples/{name}', '-B', directory, f'-DCMAKE_PREFIX_PATH={REPO / "install"}'],
                     ['cmake', '--build', directory, '-j8']):
            if subprocess.run(step, cwd=REPO, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE).returncode:
                sys.exit('build step failed: ' + ' '.join(step))


def fields(path):
    return [line.split() for line in Path(path).read_text().splitlines()]


def compare(a, b):
    """The differing cells of two dumps (their x and y), and 'length' when the counts differ."""
    x, y = fields(a), fields(b)
    return [p[:2] for p, q in zip(x, y) if p != q] + (['length'] if len(x) != len(y) else []), len(x)


def prepare():
    """The OBJ and the stage node list two stream rows read, written as write_documents.py writes them."""
    sys.path.insert(0, str(Path(__file__).parent))
    import write_documents
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / 'knot.obj').write_text(write_documents.knot_obj())
    (OUT / 'stage-nodes.txt').write_text('\n'.join(write_documents.STAGE_NODES) + '\n')


def run_widgets():
    sheet = Path(os.environ.get('WIDGET_SHEET', REPO / 'build-widgets' / 'widget_sheet'))
    rows = []
    for kind in KINDS:
        for state in ('default', 'active'):
            c_tsv, j_tsv = OUT / 'widgets' / f'{kind}-{state}-c.tsv', OUT / 'widgets' / f'{kind}-{state}-json.tsv'
            c_tsv.parent.mkdir(parents=True, exist_ok=True)
            subprocess.run([sheet, kind, state, '--dump', c_tsv], check=True)
            subprocess.run([RUNNER, REPO / 'examples' / 'scene-json' / 'widgets' / f'{kind}-{state}.json',
                            '--dump', j_tsv], check=True)
            differ, cells = compare(c_tsv, j_tsv)
            rows.append({'widget': f'{kind}-{state}', 'cells': cells, 'differing': len(differ), 'first': differ[:3],
                         'identical': not differ, 'known': False})
    print(f"widget documents identical to widget_sheet: {sum(r['identical'] for r in rows)}/{len(rows)}")
    for r in rows:
        if not r['identical']:
            print(f"  {r['widget']}: {r['differing']} of {r['cells']} cells differ")
    return rows


# ---- stream scenes ----
# (name, stream, document, example binary, argument template, times, runner
# time, runner arguments) where the template's {t} is the time in the
# example's unit, {dump} the output path, runner_time maps t to the runner's
# --time milliseconds and the runner arguments select the example's dump style.
B = lambda *p: str(REPO.joinpath(*p))
STREAMS = [
    ('text transition', 'TEXT', 'text-glyph-rain.json', B('build-text', 'text_transitions'),
     ['glyph-rain', '--time-ms', '{t}', '--dump', '{dump}'], [300, 600, 1100], lambda t: t),
    ('text transition field', 'TEXT', 'text-comet-stitch.json', B('build-text', 'text_transitions'),
     ['comet-stitch', '--set', 'trailLength=8', '--time-ms', '{t}', '--dump', '{dump}'], [300, 600, 1100], lambda t: t),
    ('text transition field, source paint', 'TEXT', 'text-glyph-fall-paint.json', B('build-text', 'text_transitions'),
     ['glyph-fall', '--set', 'phaseModel=source-paint', '--time-ms', '{t}', '--dump', '{dump}'], [300, 600, 1100], lambda t: t),
    ('model view of an OBJ', 'SPATIAL', 'model-view-knot.json', B('build-model', 'model_view'),
     [B('build-scenes', 'knot.obj'), '--size', '64x30', '--draw', 'faces', '--time', '{t}', '--turn', '0.6',
      '--background', '0b0f16', '--dump', '{dump}'], [0, 900, 1800], lambda t: t),
    ('prompt with typing effects', 'PROMPT', 'prompt-typing.json', B('build-prompt', 'prompt_catalog'),
     ['typing-embers', '{t}', '--dump', '{dump}'], [300000, 900000, 1500000], lambda t: t // 1000, ['--dump-style', 'lead']),
    ('status area', 'PROMPT', 'status-modes.json', B('build-prompt', 'prompt_catalog'),
     ['status-modes', '{t}', '--dump', '{dump}'], [300000, 900000, 1500000], lambda t: t // 1000, ['--dump-style', 'lead']),
] + [(f'stock prompt material {look}', 'PROMPT', f'prompt-look-{look}.json', B('build-prompt', 'prompt_catalog'),
      [f'first-{look}', '{t}', '--dump', '{dump}'], [300000, 1600000, 7777000], lambda t: t // 1000, ['--dump-style', 'lead'])
     for look in ('nebula', 'small-pocket', 'braille-field')] + [
    ('stock prompt material typed', 'PROMPT', 'prompt-look-chromatic-type-typed.json', B('build-prompt', 'prompt_catalog'),
     ['first-typed-chromatic-type', '{t}', '--dump', '{dump}'], [300000, 900000, 1600000], lambda t: t // 1000, ['--dump-style', 'lead']),
    ('TheDraw text', 'ASSETS', 'tdf-text.json', B('build-asset', 'asset_lab'),
     ['tdf', 'ARGAND', '--dump', '{dump}'], [0, 500, 1000], lambda t: t),
    ('material on a label', 'ASSETS', 'material-label.json', B('build-asset', 'asset_lab'),
     ['material', 'oklch-hue', '{t}', '--dump', '{dump}'], [350000, 1250000, 2050000], lambda t: t // 1000),
] + [(f'stock material {name}', 'ASSETS', f'material-stock-{name}.json', B('build-asset', 'asset_lab'),
      ['material', name, '{t}', '--dump', '{dump}'], [350000, 1250000, 2050000], lambda t: t // 1000)
     for name in ('pattern-plasma', 'pattern-aurora', 'pattern-chevrons', 'oklch-breathe', 'gradient')] + [
    ('3D graph', 'GRAPH', 'graph-3d.json', B('build-graph3d', 'graph_3d'),
     ['frame', '{t}', '--dump', '{dump}'], [0, 400000, 1200000], lambda t: t // 1000),
    ('3D graph, source layout', 'GRAPH', 'graph-3d-source.json', B('build-graph3d', 'graph_3d'),
     ['frame', '{t}', '--source', '--dump', '{dump}'], [0, 400000, 1200000], lambda t: t // 1000),
    ('stage sheet', 'STAGE', 'stage-sheet.json', B('build-stage', 'stage_sheet'),
     ['--nodes', B('build-scenes', 'stage-nodes.txt'), '--time', '{t}', '--dump', '{dump}'], [0, 700, 1500], lambda t: t),
] + [(f'stage background {name}', 'STAGE', f'stage-background-{name}.json', B('build-stage', 'stage_sheet'),
      ['--size', '80x24', '--time', '{t}', 'kind=scene'] + [f'{k}={v}' for k, v in fields.items()] + ['--dump', '{dump}'],
      [0, 1300, 5200], lambda t: t)
     for name, fields in STAGE_BACKGROUNDS.items()] + [
    ('window transition with glass', 'WINDOW', 'window-lamp-genie.json', B('build-window', 'window_catalog'),
     ['transition', 'lamp-genie', 'native', 'enter', '{t}', '--dump', '{dump}'], [250000, 500000, 900000],
     lambda t: t // 1000, [], 'scene_json_window'),
    ('window transition field', 'WINDOW', 'window-vortex-fold-native.json', B('build-window', 'window_catalog'),
     ['transition', 'vortex-fold', 'native', 'enter', '{t}', '--dump', '{dump}'], [250000, 500000, 900000],
     lambda t: t // 1000, [], 'scene_json_window'),
    ('window transition field, posed source', 'WINDOW', 'window-portal-fold-source-posed.json', B('build-window', 'window_catalog'),
     ['transition', 'portal-fold', 'source', 'exit', '{t}', 'posed', '--dump', '{dump}'], [250000, 500000, 900000],
     lambda t: t // 1000, [], 'scene_json_window'),
    ('window background', 'WINDOW', 'window-background-aurora-braille.json', B('build-window', 'window_catalog'),
     ['background', 'aurora', '{t}', 'braille', '--dump', '{dump}'], [0, 1200000, 7350000],
     lambda t: t // 1000, [], 'scene_json_window'),
    ('window background, half blocks with stars', 'WINDOW', 'window-background-plasma.json', B('build-window', 'window_catalog'),
     ['background', 'plasma', '{t}', '--dump', '{dump}'], [0, 1200000, 7350000],
     lambda t: t // 1000, [], 'scene_json_window'),
    ('window background, warp starfield', 'WINDOW', 'window-background-warp.json', B('build-window', 'window_catalog'),
     ['background', 'warp', '{t}', '--dump', '{dump}'], [0, 1200000, 7350000],
     lambda t: t // 1000, [], 'scene_json_window'),
    ('backdrop with stars', 'CAMERA', 'sky-stars.json', B('build-sky', 'camera_sky'),
     ['sky', 'stars', '--time', '{t}', '--dump', '{dump}'], [0, 1000, 2500], lambda t: t, [], 'scene_json_sky'),
    ('camera flight', 'CAMERA', 'sky-flight.json', B('build-sky', 'camera_sky'),
     ['sky', 'stars', '--flight', 'banked', '--time', '{t}', '--dump', '{dump}'], [2000, 6000, 12000], lambda t: t, [],
     'scene_json_sky'),
    ('stock sky with study stars', 'CAMERA', 'sky-stars-stock.json', B('build-sky', 'camera_sky'),
     ['sky', 'stars', '--time', '{t}', '--dump', '{dump}'], [0, 1000, 2500], lambda t: t),
    ('stock sky field, braille', 'CAMERA', 'sky-caustic-braille-stock.json', B('build-sky', 'camera_sky'),
     ['sky', 'caustic', '--sampling', 'braille', '--time', '{t}', '--dump', '{dump}'], [0, 1000, 2500], lambda t: t),
    ('stock source stars in flight', 'CAMERA', 'sky-source-flight-stock.json', B('build-sky', 'camera_sky'),
     ['sky', 'source', '--flight', 'banked', '--time', '{t}', '--dump', '{dump}'], [2000, 6000, 12000], lambda t: t),
    ('stock source stars, aerobatics on a repeating plan', 'CAMERA', 'sky-source-aerobatic-stock.json', B('build-sky', 'camera_sky'),
     ['sky', 'source', '--flight', 'aerobatic', '--time', '{t}', '--dump', '{dump}'], [3000, 15000, 24050, 61000], lambda t: t),
    ('application sky, observatory warp', 'CAMERA', 'sky-app-warp-cell-observatory.json', B('build-sky', 'camera_sky'),
     ['sky', 'app-warp', '--app-sampling', 'cell', '--app-scene', 'observatory', '--time', '{t}', '--dump', '{dump}'],
     [0, 1200, 7350], lambda t: t),
    ('application sky, braille aurora', 'CAMERA', 'sky-app-aurora-braille-windows.json', B('build-sky', 'camera_sky'),
     ['sky', 'app-aurora', '--app-sampling', 'braille', '--time', '{t}', '--dump', '{dump}'], [0, 1200, 7350], lambda t: t),
    ('weather, analytic identity', 'WEATHER', 'weather-rain-threads.json', B('build-weather', 'weather_catalog'),
     ['weather/rain-threads', '--time', '{t}', '--dump', '{dump}'], [0.6, 1.2, 2.4], lambda t: int(t * 1000), [], 'scene_json_weather'),
    ('weather, stepped identity', 'WEATHER', 'weather-snowglobe.json', B('build-weather', 'weather_catalog'),
     ['weather/snowglobe', '--time', '{t}', '--dump', '{dump}'], [0.6, 1.2, 2.4], lambda t: int(t * 1000), [], 'scene_json_weather'),
    ('surface field', 'WEATHER', 'surface-field-silk-tide.json', B('build-weather', 'weather_catalog'),
     ['surface-field/silk-tide', '--time', '{t}', '--dump', '{dump}'], [0.6, 1.2, 2.4], lambda t: int(t * 1000), [], 'scene_json_weather'),
    ('stock weather field, painted', 'WEATHER', 'weather-chrysanthemum-stock.json', B('build-weather', 'weather_catalog'),
     ['weather/chrysanthemum', '--time', '{t}', '--dump', '{dump}'], [0.6, 1.2, 2.4], lambda t: int(t * 1000), [], 'scene_json_weather'),
    ('stock weather field, oriented plane', 'WEATHER', 'weather-pressure-shell-stock.json', B('build-weather', 'weather_catalog'),
     ['weather/pressure-shell', '--time', '{t}', '--dump', '{dump}'], [0.6, 1.2, 2.4], lambda t: int(t * 1000), [], 'scene_json_weather'),
    ('stock weather field, stepped', 'WEATHER', 'weather-snowglobe-stock.json', B('build-weather', 'weather_catalog'),
     ['weather/snowglobe', '--time', '{t}', '--dump', '{dump}'], [0.6, 1.2, 2.4], lambda t: int(t * 1000), [], 'scene_json_weather'),
    ('stock surface field', 'WEATHER', 'surface-field-opal-fronts-stock.json', B('build-weather', 'weather_catalog'),
     ['surface-field/opal-fronts', '--time', '{t}', '--dump', '{dump}'], [0.6, 1.2, 2.4], lambda t: int(t * 1000), [], 'scene_json_weather'),
] + [(f'simulation view: {scene}', 'SIMVIEW', f'surface-{scene}.json', B('build-float', 'surface_flow_float'),
       [scene, '--time', '{t}', '--dump', '{dump}'], [500000, 1500000, 3000000], lambda t: t // 1000, [], 'scene_json_float')
      for scene in ('float', 'surface', 'flow', 'waterfall', 'channel', 'thickness', 'foam')]

def run_streams(only):
    rows = []
    for name, stream, doc, binary, template, times, runner_time, *extra in STREAMS:
        if only and name not in only and stream not in only: continue
        row = {'scene': name, 'stream': stream, 'document': doc, 'times': []}
        for t in times:
            c_tsv, j_tsv = OUT / 'scenes' / f'{doc}-{t}-c.tsv', OUT / 'scenes' / f'{doc}-{t}-json.tsv'
            c_tsv.parent.mkdir(parents=True, exist_ok=True)
            subprocess.run([binary] + [a.format(t=t, dump=c_tsv) for a in template], check=True)
            runner = RUNNER.parent / extra[1] if len(extra) > 1 else RUNNER
            subprocess.run([runner, REPO / 'examples' / 'scene-json' / 'scenes' / doc, '--time', str(runner_time(t)),
                            '--dump', j_tsv] + (extra[0] if extra else []), check=True)
            differ, cells = compare(c_tsv, j_tsv)
            row['times'].append({'t': t, 'cells': cells, 'differing': len(differ), 'identical': not differ,
                                 'first': differ[:3]})
        row['identical'] = all(x['identical'] for x in row['times'])
        rows.append(row)
        print(json.dumps({'scene': name, 'identical': row['identical'],
                          'times': {x['t']: x['differing'] for x in row['times']}}))
    print(f"stream scenes byte-identical: {sum(r['identical'] for r in rows)}/{len(rows)}")
    return rows

if __name__ == '__main__':
    names = [a for a in sys.argv[1:] if not a.startswith('--')]
    if '--build' in sys.argv:
        build()
    prepare()
    report = {'widgets': [] if '--streams-only' in sys.argv else run_widgets(), 'streams': [] if '--widgets-only' in sys.argv else run_streams(names)}
    json.dump(report, open(OUT / 'check-documents.json', 'w'), indent=1)
    sys.exit(not all(r['identical'] or r.get('known') for part in report.values() for r in part))

// What hangs under the headings of the front page that name a part of the SDK (apps/front/story.h, a piece called
// "parts/NAME"): a screen of six components at work, put together from the looks on their documentation pages, so that
// a change to a component is a change here.
import {highlight} from './src/js/highlight.mjs';
import {pretty} from './src/js/program.mjs';

const INK = '#120a13', LINE = '#452742', RAISED = '#1b0f1c', DIM = '#9d6d90';

// NAME: rows of tiles, from the top. A row is at least so many cells high, and a tile "component/look" so many wide; one that
// `fills` its tile is as large as the tile lets it be, and any other has the size its look has.
export const PARTS = {
    text: [[9, ['digits/count-up', 36], ['digits/hue-segments', 36], ['digits/stage-digits', 36]],
           [7, ['title/departures-flip-title', 54], ['text-reveal/station-board', 54]],
           [12, ['paragraph/notes', 46], ['text-reveal/prism-weave-as-a-paragraph', 62]],
           [7, ['coloured-text/gradient-loop', 58], ['coloured-text/aurora-field', 50]]],
    charts: [[15, ['bar-chart/radio-spectrum', 88, 'fills'], ['donut-chart/donut', 34, 'fills']],
             [17, ['line-chart/signal-throughput', 42, 'fills'], ['scatter-plot/scatter-drifting', 34, 'fills'], ['graph/graph', 46, 'fills']]],
    controls: [[9, ['button/transport', 38], ['checkbox/settings-list', 34], ['choice/radio-group-with-a-readout', 40]],
               [22, ['colour-wheel/plain', 44, 'fills'], ['prompt/nebula', 68, 'fills']]],
    windows: [[15, ['window-opening/genie', 36], ['window-opening/petal', 36], ['window-opening/venetian', 36]],
              [15, ['window-opening/shard', 36], ['window-opening/origami', 36], ['window-opening/vortex-fold', 36]]],
    skies: [[17, ['stars/oblique-sky', 64, 'fills'], ['background/palette-field', 44, 'fills']],
            [14, ['weather/livewire', 36, 'fills'], ['weather/snow-globe', 36, 'fills'], ['weather/starburst', 36, 'fills']]],
    space: [[19, ['model/turning-knot', 60, 'fills'], ['graph-in-space/plain', 56, 'fills']],
            [16, ['hung-panel/plain', 40], ['camera-flight/barrel-roll', 76, 'fills']]],
};
// Where the tiles of a screen are the same component or two, the caption is the look.
const LOOKS = new Set(['windows', 'skies']);

// A short screen, as its commands and as what they draw, side by side: "parts/example".
const EXAMPLE = [
    {op: 'panel', id: 'night', framed: true, fill: INK, title: {text: ' THE NIGHT FESTIVAL '}},
    {op: 'box', id: 'all', parent: 'night', kind: 'column', gap: 1,
     items: [{growColumns: true, rows: {max: 1, bounded: true}}, {growColumns: true, growRows: true},
             {growColumns: true, rows: {max: 1, bounded: true}}, {growColumns: true, rows: {max: 1, bounded: true}}]},
    {op: 'text-effect', id: 'doors', parent: 'all', text: 'Doors open at 19:30', foreground: '#fff1ea', transition: 'constellation-type'},
    {op: 'plot', id: 'seats', parent: 'all', kind: 'donut', sampling: 'braille', holeRatio: 0.6, sampleColors: true,
     data: [{y: 5, color: '#f0434f'}, {y: 3, color: '#c465f5'}, {y: 4, color: '#ff8b3d'}, {y: 2, color: '#ff5c9e'}]},
    {op: 'progress', id: 'sold', parent: 'all', maximum: 100, filled: {foreground: '#ff8b3d'},
     value: {expression: {round: {wave: {shape: 'sine', periodUs: 5000000, min: 40, max: 90}}}}},
    {op: 'button', id: 'book', parent: 'all', label: 'Book a seat'},
];
const INKS = {s: '#f7c65f', n: '#c465f5', k: '#ff5c9e', f: '#ff8b3d', c: DIM};
// A line of code as labels, one for each run of a colour: [[text, colour]].
const runsOf = line => [...highlight(line, 'json').matchAll(/<span class="tok-(\w+)">(.*?)<\/span>|([^<]+)/g)]
    .map(([, kind, inside, plain]) => [(inside ?? plain).replace(/&lt;/g, '<').replace(/&gt;/g, '>').replace(/&amp;/g, '&'), INKS[kind] ?? '#e2c1d1']);
function example(narrow) {
    const exactly = n => ({min: n, max: n, bounded: true}), code = EXAMPLE.flatMap(step => pretty(step, 84).split('\n')), wide = 88, beside = 44, rows = code.length + 2;
    const tile = (id, title) => ({op: 'panel', id, parent: 'row', framed: true, glyphs: {style: 'rounded'}, border: {foreground: LINE}, fill: RAISED, padding: {left: 1, right: 1}, title: {text: ` ${title} `, style: {foreground: DIM}}});
    const steps = [{op: 'panel', id: 'screen', fill: INK}, {op: 'box', id: 'row', parent: 'screen', kind: 'row', items: [...(narrow ? [] : [{growRows: true, columns: exactly(wide)}]), {growRows: true, growColumns: true, columns: {min: beside}}]}];
    if (!narrow) {
        steps.push(tile('code', 'THE SCENE'), {op: 'box', id: 'lines', parent: 'code', kind: 'column', item: {growColumns: true, rows: exactly(1)}});
        code.forEach((line, y) => {
            const runs = runsOf(line);
            steps.push({op: 'box', id: `line${y}`, parent: 'lines', kind: 'row', items: runs.map(([text]) => ({columns: exactly(text.length)}))});
            runs.forEach(([text, foreground], i) => steps.push({op: 'label', id: `line${y}-${i}`, parent: `line${y}`, text, foreground}));
        });
    }
    steps.push(tile('drawn', 'WHAT IT DRAWS'), ...EXAMPLE.map(step => ({...step, parent: step.parent ?? 'drawn'})));
    return {title: 'example', size: [narrow ? beside : wide + beside, narrow ? 24 : rows], palette: 'desert', steps};
}

// {name: document}, from the components as site/components.mjs reads them.
export function partsOf(components) {
    const looks = new Map(components.flatMap(c => c.looks.map(look => [`${c.slug}/${look.slug}`, {component: c.name, look}])));
    // For a narrow window: the first component of each row, as many as make a screen about as high as it is wide.
    const narrow = rows => { let high = 0; return rows.filter(([rows]) => { const there = high < 18; high += there ? rows : 0; return there; }).map(([rows, first]) => [rows, first]); };
    const size = rows => [Math.max(...rows.map(([, ...tiles]) => tiles.reduce((sum, [, columns]) => sum + columns, 0))), rows.reduce((sum, [high]) => sum + high, 0)];
    const all = Object.entries(PARTS).flatMap(([name, rows]) => [[name, rows], [`${name}-narrow`, narrow(rows)]]);
    return {example: example(false), 'example-narrow': example(true), ...Object.fromEntries(all.map(([name, rows]) => {
        const grow = {growColumns: true, growRows: true};
        const steps = [{op: 'panel', id: 'screen', fill: INK}, {op: 'box', id: 'rows', parent: 'screen', kind: 'column', items: rows.map(([high]) => ({growColumns: true, growRows: true, rows: {min: high}}))}];
        const taken = new Set(['screen', 'rows']);
        rows.forEach(([, ...row], r) => {
            steps.push({op: 'box', id: `row${r}`, parent: 'rows', kind: 'row', items: row.map(([, wide]) => ({growRows: true, growColumns: true, columns: {min: wide}}))});
            row.forEach(([key, , fills], i) => {
                const found = looks.get(key), tile = `tile${r}${i}`;
                if (!found) throw new Error(`site/parts.mjs: ${name} has ${key}, which no component shows`);
                steps.push({op: 'panel', id: tile, parent: `row${r}`, framed: true, glyphs: {style: 'rounded'}, border: {foreground: LINE}, fill: RAISED,
                            title: {text: ` ${(LOOKS.has(name.replace('-narrow', '')) ? found.look.name ?? found.look.title : found.component).toUpperCase()} `, style: {foreground: DIM}}});
                // The look's own ground is the tile; the box that holds it in the middle of its scene holds it in the middle of the tile.
                const own = {screen: tile, middle: `${tile}-middle`};
                // A component's plain look calls its elements "plain"; here there may be several of those.
                const named = key.endsWith('/plain') ? JSON.parse(JSON.stringify(found.look.steps).replace(/"(\/(?:element\/)?)?plain(?=["/-])/g, `"$1${key.slice(0, -6)}`)) : found.look.steps;
                for (const step of named) {
                    if (step.id === 'screen') continue;
                    const id = own[step.id] ?? step.id;
                    if (step.id !== undefined && step.op !== 'trigger' && !steps.some(s => s.id === id && s.op === step.op) && taken.has(id)) throw new Error(`site/parts.mjs: ${name} has two things called ${id}`);
                    taken.add(id);
                    steps.push({...step, ...(step.id === undefined || step.op === 'trigger' ? {} : {id}), ...(step.parent ? {parent: own[step.parent] ?? step.parent} : {}),
                                ...(step.id === 'middle' && fills ? {item: grow} : {})});
                }
            });
        });
        return [name, {title: name, size: size(rows), palette: 'desert', steps}];
    }))};
}

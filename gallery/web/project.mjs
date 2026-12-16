// Workshop projects: the argand.project.v2 model (gallery/PROJECT.md),
// its validation, the importer and exporter for the argand.project.v1
// shape, and the compiler to a scene document (the same {size, timeUs,
// steps} the scene-json runner and the Gallery play). Pure functions: no
// DOM, no module.
//
// A project is in one of two vocabularies. "scene" (the default): elements
// are the registry's element ops, placed in slots. "catalog": the
// catalog command vocabulary (catalog/), which the catalog projects are
// written in; elements are the catalog component kinds and every command is a
// catalog command, compiled as the v1 format defines it
// and played in a catalog scene.
export const SCHEMA = 'argand.project.v2', V1 = 'argand.project.v1';
// A file of an earlier version says this before its number.
const said = value => isObject(value) && typeof value.schema === 'string' ? value.schema.replace(/^nocturne\./, 'argand.') : undefined;  // earlier
export const ROOT = '__screen', LAYERS = '__layers', ACTIVATION = '/__activation';
const ID = /^[A-Za-z0-9_.-]{1,63}$/;
const isObject = v => v !== null && typeof v === 'object' && !Array.isArray(v);
const integer = (v, lo, hi, what) => {
    if (!Number.isInteger(v) || v < lo || v > hi) throw new RangeError(`${what} must be an integer from ${lo} to ${hi}`);
};

// The catalog component kinds.
export const CATALOG_WIDGET_KINDS = ['text', 'box', 'rule', 'button', 'item', 'cursor', 'progress', 'bars', 'pie', 'donut', 'scatter', 'line',
                                 'digits', 'edge', 'checkbox', 'radio', 'select', 'scrollbar'];
export const CATALOG_ROOT_KINDS = ['window', 'emitter', 'field', 'text-transition', 'graph-node', 'area', 'indicator', 'mesh', 'surface',
                               'cell-art', 'stage-component'];
export const CATALOG_KINDS = [...CATALOG_WIDGET_KINDS, ...CATALOG_ROOT_KINDS];
const appearanceKeys = kind => ['foreground', ...(CATALOG_WIDGET_KINDS.includes(kind) || ['cell-art', 'stage-component'].includes(kind) ? ['background'] : []),
                                ...(!['graph-node', 'indicator', 'text-transition', 'field'].includes(kind) ? ['opacity'] : []),
                                ...(CATALOG_WIDGET_KINDS.includes(kind) || ['area', 'window'].includes(kind) ? ['border'] : [])];

export function createProject({name = 'Untitled', columns = 80, rows = 24, background = '#0b1016', vocabulary = 'scene', seed = 2030} = {}) {
    const p = {schema: SCHEMA, name, viewport: {columns, rows}, background, timeUs: 0, seed, commands: [], elements: [], timeline: []};
    if (vocabulary === 'catalog') { p.vocabulary = 'catalog'; p.old = {prompt: {active: true, text: ''}, final: [], resources: {}}; }
    return p;
}

const slotId = id => `${id}__at`;
export const isReserved = id => id === ROOT || id === LAYERS || id.endsWith('__at');
export const isCatalog = p => p?.vocabulary === 'catalog';
const catalogId = e => Number(e.id.slice(1));

// An element's root: itself, or the element at the top of its parent chain.
export function rootOf(project, id) {
    let e = project.elements.find(x => x.id === id);
    for (let depth = 0; e?.parent && depth < 64; depth++) e = project.elements.find(x => x.id === e.parent);
    return e ?? null;
}
// An element and every element under it, in project order.
export function subtree(project, id) {
    const ids = new Set([id]);
    for (const e of project.elements) if (e.parent && ids.has(e.parent)) ids.add(e.id);
    return project.elements.filter(e => ids.has(e.id));
}

function validateCatalogCommands(list, what) {
    if (!Array.isArray(list) || !list.every(c => isObject(c) && typeof c.op === 'string')) throw new TypeError(`${what} must be catalog command objects`);
}

export function validateProject(value) {
    if (!isObject(value)) throw new TypeError('A project is a JSON object');
    const allowed = ['schema', 'name', 'viewport', 'background', 'timeUs', 'seed', 'commands', 'elements', 'timeline', 'notes', 'vocabulary', 'old'];
    for (const k of Object.keys(value)) if (!allowed.includes(k)) throw new TypeError(`Unknown project field "${k}"`);
    if (said(value) !== SCHEMA) throw new TypeError(`Unsupported schema ${JSON.stringify(value.schema)}`);
    if (value.vocabulary !== undefined && value.vocabulary !== 'scene' && value.vocabulary !== 'catalog')
        throw new TypeError('vocabulary is "scene" or "catalog"');
    const catalog = isCatalog(value);
    if (typeof value.name !== 'string') throw new TypeError('Project name must be text');
    if (!isObject(value.viewport)) throw new TypeError('viewport must be {columns, rows}');
    integer(value.viewport.columns, 4, 512, 'viewport.columns');
    integer(value.viewport.rows, 2, 256, 'viewport.rows');
    if (typeof value.background !== 'string' || !/^#[0-9a-f]{6}([0-9a-f]{2})?$/i.test(value.background))
        throw new TypeError('background must be "#rrggbb"');
    if (catalog && value.background.length !== 7) throw new TypeError('a catalog project background is "#rrggbb"');
    integer(value.timeUs, 0, Number.MAX_SAFE_INTEGER, 'timeUs');
    if (value.seed !== undefined) integer(value.seed, 0, 0xffffffff, 'seed');
    if (!Array.isArray(value.commands) || !value.commands.every(isObject)) throw new TypeError('commands must be command objects');
    if (catalog) {
        validateCatalogCommands(value.commands, 'commands');
        if (value.commands.some(c => c.op === 'reset' || c.op === 'resize')) throw new TypeError('catalog project commands must not reset or resize the project');
        const o = value.old;
        if (!isObject(o)) throw new TypeError('a catalog project keeps its prompt, final commands and resources in "old"');
        for (const k of Object.keys(o)) if (!['prompt', 'initialPromptText', 'final', 'resources'].includes(k)) throw new TypeError(`Unknown field "old.${k}"`);
        if (!isObject(o.prompt) || typeof o.prompt.text !== 'string') throw new TypeError('old.prompt needs its text');
        if (o.initialPromptText !== undefined && typeof o.initialPromptText !== 'string') throw new TypeError('old.initialPromptText is text');
        validateCatalogCommands(o.final, 'old.final');
        if (!isObject(o.resources)) throw new TypeError('old.resources is an object');
    } else if (value.old !== undefined) throw new TypeError('"old" belongs to catalog projects');
    if (!Array.isArray(value.elements)) throw new TypeError('elements must be an array');
    const ids = new Set();
    for (const e of value.elements) {
        if (!isObject(e)) throw new TypeError('An element is an object');
        for (const k of Object.keys(e)) if (!['id', 'op', 'name', 'x', 'y', 'width', 'height', 'fields', 'activation', 'parent', 'appearance'].includes(k))
            throw new TypeError(`Unknown element field "${k}"`);
        if (typeof e.id !== 'string' || !ID.test(e.id) || isReserved(e.id)) throw new TypeError(`Bad element id ${JSON.stringify(e.id)}`);
        if (ids.has(e.id)) throw new TypeError(`Duplicate element id ${e.id}`);
        if (typeof e.op !== 'string') throw new TypeError(`${e.id}: op must be an element op name`);
        if (typeof e.name !== 'string') throw new TypeError(`${e.id}: name must be text`);
        if (catalog) {
            if (!/^e[1-9][0-9]{0,4}$/.test(e.id) || catalogId(e) > 65535) throw new TypeError(`${e.id}: an catalog element id is e1 to e65535`);
            if (!CATALOG_KINDS.includes(e.op)) throw new TypeError(`${e.id}: "${e.op}" is not an catalog component kind`);
            integer(e.x, -2147483648, 2147483647, `${e.id}.x`); integer(e.y, -2147483648, 2147483647, `${e.id}.y`);
            integer(e.width, 1, 2147483647, `${e.id}.width`); integer(e.height, 1, 2147483647, `${e.id}.height`);
            for (const k of ['op', 'id', 'x', 'y', 'width', 'height', 'kind']) if (k in e.fields) throw new TypeError(`${e.id}: "${k}" is owned by the project, not fields`);
            if (e.appearance !== undefined) {
                if (!isObject(e.appearance)) throw new TypeError(`${e.id}: appearance is an object`);
                for (const [k, v] of Object.entries(e.appearance)) {
                    if (!appearanceKeys(e.op).includes(k)) throw new TypeError(`${e.id}: ${e.op} has no appearance ${k}`);
                    if (k === 'foreground' || k === 'background') integer(v, 0, 0xffffff, `${e.id}.appearance.${k}`);
                    else if (k === 'opacity' && !(typeof v === 'number' && v >= 0 && v <= 1)) throw new RangeError(`${e.id}: opacity is 0..1`);
                    else if (k === 'border' && !['none', 'rounded', 'square', 'double', 'heavy'].includes(v)) throw new TypeError(`${e.id}: unknown border ${v}`);
                }
            }
            if (e.parent !== undefined) throw new TypeError(`${e.id}: catalog elements have no parent`);
            validateCatalogCommands(e.activation, `${e.id}: activation`);
        } else {
            integer(e.x, 0, 4095, `${e.id}.x`); integer(e.y, 0, 4095, `${e.id}.y`);
            integer(e.width, 1, 4096, `${e.id}.width`); integer(e.height, 1, 4096, `${e.id}.height`);
            if (!isObject(e.fields)) throw new TypeError(`${e.id}: fields must be an object`);
            for (const k of ['op', 'id', 'parent']) if (k in e.fields) throw new TypeError(`${e.id}: "${k}" is owned by the project, not fields`);
            // A parent is an earlier element: the element is its child op
            // (a window in a workspace, a layer on a modal stack), placed by it.
            if (e.parent !== undefined && (typeof e.parent !== 'string' || !ids.has(e.parent)))
                throw new TypeError(`${e.id}: parent must name an earlier element`);
            if (e.appearance !== undefined) throw new TypeError(`${e.id}: appearance belongs to catalog elements`);
            if (!Array.isArray(e.activation) || !e.activation.every(isObject)) throw new TypeError(`${e.id}: activation must be command objects`);
        }
        if (!isObject(e.fields)) throw new TypeError(`${e.id}: fields must be an object`);
        ids.add(e.id);
    }
    if (!Array.isArray(value.timeline)) throw new TypeError('timeline must be an array');
    let previous = 0;
    for (const t of value.timeline) {
        if (!isObject(t) || !isObject(t.command)) throw new TypeError('A timeline event is {timeUs, command}');
        integer(t.timeUs, 0, Number.MAX_SAFE_INTEGER, 'timeline timeUs');
        if (t.timeUs < previous) throw new RangeError('timeline must be in time order');
        previous = t.timeUs;
    }
    return value;
}

const stack = (id, parent, columns, rows, left = 0, top = 0) => ({
    op: 'box', id, parent, kind: 'stack', padding: {left, top},
    item: {columns: {min: columns, max: columns, bounded: true}, rows: {min: rows, max: rows, bounded: true}},
});

// The scene document. A scene project: a screen panel in the background
// colour, one stack that layers every element, and per element a slot
// placing it at x, y with exactly width x height cells, in project order
// (later elements on top); an element with a parent goes straight into its
// parent, which places it. The project's commands come first, each
// element's activation becomes a trigger on its "activated" event, and
// timeline events become advances. At most 5535 elements carry activation
// (trigger ids 60000..65535). A catalog project compiles as the v1
// Workshop compiled it (compileOld). doc.owners[i] is the element step i
// belongs to, or null.
export function compileProject(project) {
    const p = validateProject(project);
    if (isCatalog(p)) return compileOld(p);
    const {columns, rows} = p.viewport;
    const steps = [{op: 'panel', id: ROOT, fill: p.background}, stack(LAYERS, ROOT, columns, rows), ...p.commands];
    const owners = steps.map(() => null);
    for (const e of p.elements) {
        if (!e.parent) { steps.push(stack(slotId(e.id), LAYERS, e.width, e.height, e.x, e.y)); owners.push(e.id); }
        steps.push({op: e.op, id: e.id, parent: e.parent ?? slotId(e.id), ...e.fields});
        owners.push(e.id);
    }
    // A trigger fires on its event while its source condition holds: the
    // source is a constant that always does.
    if (p.elements.some(e => e.activation.length)) { steps.push({op: 'define', path: ACTIVATION, value: 1}); owners.push(null); }
    p.elements.forEach((e, i) => {
        if (e.activation.length) {
            steps.push({op: 'trigger', id: 60000 + i, source: ACTIVATION, threshold: 0, event: `/element/${e.id}/activated`, commands: e.activation});
            owners.push(e.id);
        }
    });
    for (const t of p.timeline) { steps.push({advance: t.timeUs}, t.command); owners.push(null, null); }
    const doc = {size: [columns, rows], timeUs: p.timeUs, steps};
    Object.defineProperty(doc, 'owners', {value: owners, enumerable: false});
    return doc;
}

// Which element a step of the compiled document belongs to, for errors.
export function elementAt(project, stepIndex) {
    const id = compileProject(project).owners[stepIndex];
    return id ? project.elements.find(e => e.id === id) ?? null : null;
}

// ---- the catalog vocabulary ----

const hex = n => '#' + (n >>> 0 & 0xffffff).toString(16).padStart(6, '0');
const rgb = text => parseInt(text.slice(1, 7), 16);

// One catalog element's commands.
function catalogElementCommands(e, width, height) {
    const g = {x: e.x, y: e.y, width: e.width, height: e.height}, props = structuredClone(e.fields), id = catalogId(e);
    const center = [g.x + g.width / 2 - width / 2, height - 2 * (g.y + g.height / 2), 0];
    if (CATALOG_WIDGET_KINDS.includes(e.op)) return [{op: 'widget', id, kind: e.op, ...g, ...props}];
    if (e.op === 'window') return [{op: 'window', id, ...props, position: center, width: g.width, height: g.height * 2}];
    if (e.op === 'emitter') return [{op: 'emitter', id, ...props, position: center, extent: [g.width / 2, g.height, 1]}];
    if (e.op === 'field') return [{op: 'field', ...props, x: g.width / 2, y: g.height / 2, surface: {...g}}];
    if (e.op === 'text-transition') return [{op: 'text', id, ...props, local: true, x: g.x, y: g.y, width: g.width}];
    if (e.op === 'graph-node') return [{op: 'node', id, ...props, position: center, minColumns: Math.max(8, g.width), maxColumns: Math.max(8, g.width)}];
    if (e.op === 'area') { const text = props.text ?? ''; delete props.text; return [{op: 'area', id, ...g, ...props}, {op: 'status', id, area: id, text, mode: 'static', durationMs: 0}]; }
    if (e.op === 'indicator') return [{op: 'indicator', id, x: g.x, y: g.y, ...props}];
    if (e.op === 'stage-component') { const kind = props.stageKind; delete props.stageKind; return [{op: 'source-stage-component', id, kind, ...g, ...props}]; }
    if (e.op === 'cell-art') {
        const {cells, sourceWidth, ...options} = props;
        if (!Array.isArray(cells) || !Number.isInteger(sourceWidth) || sourceWidth < 1 || g.width * g.height > width * height)
            throw new RangeError(`${e.id}: cell art must fit the project viewport`);
        const output = Array.from({length: g.width * g.height}, (_, i) => {
            const x = i % g.width, y = Math.floor(i / g.width);
            return x < sourceWidth ? (cells[y * sourceWidth + x] ?? [0, 0, 0]) : [0, 0, 0];
        });
        return [{op: 'cell-art', id, ...g, ...options, cells: output}];
    }
    const left = center[0] - g.width / 2, right = center[0] + g.width / 2, top = center[1] + g.height, bottom = center[1] - g.height;
    const surfaceId = e.op === 'surface' ? id : 0;
    const triangles = [{a: [left, top, 0], b: [right, top, 0], c: [right, bottom, 0], color: props.color, alpha: props.alpha, surfaceId},
                       {a: [left, top, 0], b: [right, bottom, 0], c: [left, bottom, 0], color: props.color, alpha: props.alpha, surfaceId}];
    const out = [];
    if (surfaceId) { const {color, alpha, ...settings} = props; out.push({op: 'surface', id: surfaceId, ...settings}); }
    out.push({op: 'mesh', append: true, sampling: props.sampling ?? 'braille', triangles});
    return out;
}

// A catalog project as the v1 format compiles it: the
// catalog's default world reset to the project, the base commands, the prompt,
// each element with its appearance folded into materials, the timeline up
// to the project's time and the final commands; later timeline events
// become advances. Every command is passed to the catalog vocabulary as it
// is: none is translated here.
function compileOld(p) {
    const {columns: width, rows: height} = p.viewport;
    const background = rgb(p.background), owners = [];
    const prompt = {...p.old.prompt};
    delete prompt.text; delete prompt.appearance;
    const plan = [{op: 'reset', seed: p.seed ?? 2030}, {op: 'resize', width, height}, {op: 'environment', style: 'solid', background, stars: 0},
                  {op: 'floor', enabled: false, visible: false},
                  {op: 'camera', profile: 'default', position: [0, 0, 120], yaw: 0, pitch: 0, roll: 0, orthographic: true, span: width},
                  {op: 'material', id: 1, space: 'rgb', channels: {r: 223 / 255, g: 216 / 255, b: 201 / 255}},
                  {op: 'material', id: 2, space: 'rgb', channels: {r: 20 / 255, g: 29 / 255, b: 39 / 255}}];
    plan.push(...p.commands, {op: 'prompt', ...prompt}, {op: 'draft', text: p.old.initialPromptText ?? p.old.prompt.text, emitWeather: false});
    if (p.old.prompt.appearance) plan.push({op: 'prompt-appearance', ...p.old.prompt.appearance});
    owners.push(...plan.map(() => null));
    const used = new Set([0, 1, 2]);
    const collect = list => {
        for (const c of list) {
            if (c.op === 'material') used.add(c.id);
            for (const k of ['material', 'backgroundMaterial']) if (c[k] !== undefined) used.add(c[k]);
            if (c.op === 'batch') collect(c.commands);
        }
    };
    collect(p.commands); collect(p.old.final); collect(p.timeline.map(e => e.command));
    for (const e of p.elements) collect(e.activation);
    for (const e of p.elements) for (const k of ['material', 'backgroundMaterial']) if (e.fields[k] !== undefined) used.add(e.fields[k]);
    let next = 15;
    const colors = new Map();
    const material = (value, owner) => {
        if (colors.has(value)) return colors.get(value);
        while (used.has(next) && next > 0) next--;
        if (!next) throw new RangeError('No free catalog material slot: inherit an existing material or reuse a color');
        const id = next--;
        used.add(id);
        colors.set(value, id);
        plan.push({op: 'material', id, space: 'rgb', channels: {r: (value >>> 16) / 255, g: ((value >>> 8) & 255) / 255, b: (value & 255) / 255}});
        owners.push(owner);
        return id;
    };
    for (const original of p.elements) {
        const e = structuredClone(original), a = e.appearance ?? {}, props = e.fields;
        if (a.foreground !== undefined) {
            if (['graph-node', 'mesh', 'surface'].includes(e.op)) props.color = a.foreground;
            else if (e.op === 'stage-component') props.fg = a.foreground;
            else if (e.op === 'cell-art') props.cells = props.cells.map(c => [c[0], a.foreground, c[2]]);
            else props.material = material(a.foreground, e.id);
        }
        if (a.background !== undefined) {
            if (e.op === 'stage-component') props.bg = a.background;
            else if (e.op === 'cell-art') props.cells = props.cells.map(c => [c[0], c[1], a.background]);
            else props.backgroundMaterial = material(a.background, e.id);
        }
        if (a.opacity !== undefined) {
            if (e.op === 'stage-component') props.fgOpacity = props.bgOpacity = Math.round(a.opacity * 1000);
            else props.alpha = a.opacity;
        }
        if (a.border !== undefined) props.border = a.border;
        const commands = catalogElementCommands(e, width, height);
        plan.push(...commands);
        owners.push(...commands.map(() => original.id));
    }
    for (const t of p.timeline) if (t.timeUs <= p.timeUs) { plan.push({op: 'time', timeUs: t.timeUs}, t.command); owners.push(null, null); }
    if (p.timeUs) { plan.push({op: 'time', timeUs: p.timeUs}); owners.push(null); }
    plan.push(...p.old.final);
    owners.push(...p.old.final.map(() => null));
    for (const t of p.timeline) if (t.timeUs > p.timeUs) { plan.push({advance: t.timeUs}, t.command); owners.push(null, null); }
    const doc = {vocabulary: 'catalog', seed: p.seed ?? 2030, size: [width, height], timeUs: p.timeUs, steps: plan};
    Object.defineProperty(doc, 'owners', {value: owners, enumerable: false});
    return doc;
}

// A catalog element's activation as a v1 project runs it.
export function activationCommand(project, id) {
    const e = project.elements.find(x => x.id === id);
    return e?.activation.length ? (isCatalog(project) ? {op: 'batch', commands: e.activation} : null) : null;
}

// A new catalog element, as a v1 project places one.
export function placeCatalog(kind, id, x = 6, y = 5) {
    if (!CATALOG_KINDS.includes(kind)) throw new TypeError(`"${kind}" is not an catalog component kind`);
    if (!CATALOG_WIDGET_KINDS.includes(kind) && kind !== 'window') {
        const defaults = {
            emitter: {effect: 'weather/snowglobe', count: 100, runningTimeMs: 1000, lifetimeMinMs: 3000, lifetimeMaxMs: 3000, gravity: [0, 0, 0],
                      velocity: [0, 0, 0], spread: [0, 0, 0], sizeMin: 1, sizeMax: 2, material: 1, alpha: 1, sampling: 'braille'},
            field: {effect: 'surface-field/silk-tide', lifeMs: 5000, speed: 4, strength: 1, material: 1, continuous: true},
            'text-transition': {text: 'Message', effect: 'text/prism-weave', durationMs: 600, staggerMs: 12, material: 1},
            'graph-node': {label: 'Node', detail: '', pinned: true, showDetail: false, showKind: false, showStatus: false, showSha: false, color: 0xa3cabe},
            area: {text: 'Status', border: 'rounded', alpha: .8, material: 1, padding: 1, layout: 'direct'},
            indicator: {sequence: '⠋⠙⠹⠸⠼⠴⠦⠧⠇⠏', stepMs: 100, material: 1},
            mesh: {color: 0xa3cabe, alpha: .8, sampling: 'braille'},
            surface: {color: 0xa3cabe, alpha: .8, friction: .5, restitution: .2},
            'cell-art': {cells: [[78, 0xdfd8c9, 0x141d27], [79, 0xdfd8c9, 0x141d27], [67, 0xdfd8c9, 0x141d27], [84, 0xdfd8c9, 0x141d27]], sourceWidth: 4,
                         alpha: 1, layer: 'overlay'},
            'stage-component': {text: 'Text', stageKind: 'text', fg: 0xdfd8c9, bg: 0x141d27, fgOpacity: 1000, bgOpacity: 800},
        };
        return {id, op: kind, name: kind, x, y, width: kind === 'indicator' ? 2 : 24, height: kind === 'indicator' ? 2 : 8,
                fields: structuredClone(defaults[kind]), activation: []};
    }
    const plot = ['bars', 'pie', 'donut', 'scatter', 'line'].includes(kind);
    const compact = ['button', 'item', 'checkbox', 'radio', 'select', 'rule', 'cursor', 'scrollbar'].includes(kind);
    const width = kind === 'cursor' ? 2 : kind === 'scrollbar' ? 2 : plot ? 26 : 24;
    const height = kind === 'cursor' ? 2 : kind === 'scrollbar' ? 12 : compact ? 3 : plot ? 10 : 7;
    const fields = kind === 'window' ? {title: 'Window', text: 'Document', alpha: 1, durationMs: 0, effect: 'window-transition/glass-dissolve'}
        : {text: kind === 'text' ? 'Text' : kind, padding: kind === 'text' ? 0 : 1, border: compact ? 'none' : 'rounded', material: 1,
           backgroundMaterial: 2, alpha: 1, enabled: true};
    if (plot) Object.assign(fields, {data: kind === 'scatter' ? [.1, .2, .3, .7, .6, .4, .8, .9] : [.2, .5, .35, .8, .6, .95], sampling: 'braille'});
    if (['pie', 'donut'].includes(kind)) Object.assign(fields, {revealMs: 0, cellAspect: 2});
    if (['progress', 'digits', 'scrollbar'].includes(kind)) Object.assign(fields, {value: 65, min: 0, max: 100});
    if (kind === 'cursor') Object.assign(fields, {text: '▏', padding: 0, active: true, pulseMs: 900});
    return {id, op: kind, name: kind, x, y, width, height, fields, activation: []};
}

// The catalog op a catalog element kind compiles to: its inspector's field table.
export const catalogOpOf = kind => CATALOG_WIDGET_KINDS.includes(kind) ? 'widget'
    : ({'text-transition': 'text', 'graph-node': 'node', 'stage-component': 'source-stage-component'})[kind] ?? kind;

// ---- argand.project.v1 ----

// A catalog project, unchanged, in the catalog vocabulary: every element kind,
// command, timeline event, final command, prompt and resource of the v1
// schema is kept, and exportV1 writes the same project back.
export function importV1Catalog(value) {
    if (said(value) !== V1) throw new TypeError('Not an argand.project.v1 project');
    const flat = !isObject(value.prompt) && !Array.isArray(value.final) && (value.viewport !== undefined || value.elements?.some(e => !e.geometry));
    if (flat) throw new TypeError('This v1 project is not in the v1 schema\'s own shape (geometry, props, events); import it as stock components');
    integer(value.width, 4, 512, 'width'); integer(value.height, 2, 256, 'height');
    integer(value.background, 0, 0xffffff, 'background');
    const p = createProject({name: typeof value.name === 'string' ? value.name : 'Imported', columns: value.width, rows: value.height,
                             background: hex(value.background), vocabulary: 'catalog', seed: value.seed ?? 2030});
    p.timeUs = value.timeUs ?? 0;
    p.commands = structuredClone(value.commands ?? []);
    p.timeline = structuredClone(value.timeline ?? []);
    p.old = {prompt: structuredClone(value.prompt ?? {active: true, text: ''}), final: structuredClone(value.final ?? []),
             resources: structuredClone(value.resources ?? {})};
    if (value.initialPromptText !== undefined) p.old.initialPromptText = value.initialPromptText;
    for (const e of value.elements ?? []) {
        const element = {id: `e${e.id}`, op: e.kind, name: e.name, ...e.geometry, fields: structuredClone(e.props ?? {}),
                         activation: structuredClone(e.events?.activate ?? [])};
        if (e.appearance !== undefined) element.appearance = structuredClone(e.appearance);
        p.elements.push(element);
    }
    return {project: validateProject(p), warnings: []};
}

export function exportV1(project) {
    const p = validateProject(project);
    if (!isCatalog(p)) throw new TypeError('Only a project in the catalog vocabulary exports as argand.project.v1');
    const out = {schema: V1, name: p.name, seed: p.seed ?? 2030, width: p.viewport.columns, height: p.viewport.rows,
                 background: rgb(p.background), timeUs: p.timeUs, timeline: structuredClone(p.timeline), final: structuredClone(p.old.final)};
    if (p.old.initialPromptText !== undefined) out.initialPromptText = p.old.initialPromptText;
    Object.assign(out, {commands: structuredClone(p.commands), resources: structuredClone(p.old.resources), prompt: structuredClone(p.old.prompt),
                        elements: p.elements.map(e => {
                            const element = {id: catalogId(e), kind: e.op, name: e.name, geometry: {x: e.x, y: e.y, width: e.width, height: e.height},
                                         props: structuredClone(e.fields), events: {activate: structuredClone(e.activation)}};
                            if (e.appearance !== undefined) element.appearance = structuredClone(e.appearance);
                            return element;
                        })});
    return JSON.stringify(out, null, 2) + '\n';
}

// A catalog project translated to this SDK's stock element ops: starters(kind)
// gives the new op and starting fields for a catalog widget kind (the
// Workshop takes them from the catalogue's widget documents); the v1
// properties that have a new field are carried over, the rest are
// reported, never guessed. Only widget kinds have a stock counterpart.
export function importV1(value, starters) {
    if (said(value) !== V1) throw new TypeError('Not an argand.project.v1 project');
    const warnings = [];
    // viewport: {width, height}, {columns, rows}, [columns, rows], or width and height at the top
    const v = value.viewport;
    const size = Array.isArray(v) ? v : v && typeof v === 'object' ? [v.width ?? v.columns, v.height ?? v.rows] : [value.width, value.height];
    const fit = (n, lo, hi, fallback, what) => {
        if (Number.isInteger(n) && n >= lo && n <= hi) return n;
        warnings.push(`${what} ${JSON.stringify(n)} is not ${lo}..${hi}; ${n === undefined ? 'using' : 'replaced with'} ${fallback}`);
        return fallback;
    };
    const columns = fit(size[0], 4, 512, 80, 'viewport width'), rows = fit(size[1], 2, 256, 24, 'viewport height');
    let background = '#0b1016';
    if (typeof value.background === 'number' && value.background >= 0 && value.background <= 0xffffff) background = hex(value.background);
    else if (typeof value.background === 'string' && /^#[0-9a-f]{6}([0-9a-f]{2})?$/i.test(value.background)) background = value.background;
    else warnings.push(`background ${JSON.stringify(value.background)} is not a colour; using ${background}`);
    const p = createProject({name: typeof value.name === 'string' ? value.name : 'Imported', columns, rows, background});
    if (Number.isInteger(value.seed)) p.seed = value.seed;
    if (Number.isInteger(value.timeUs)) p.timeUs = value.timeUs;
    for (const c of value.commands ?? []) {
        if (c?.op === 'environment' && typeof c.background === 'number') { p.background = hex(c.background); continue; }
        warnings.push(`catalog command "${c?.op}" has no stock counterpart and was left out (import in the catalog vocabulary keeps it)`);
    }
    if (typeof value.prompt?.text === 'string' && value.prompt.text)
        warnings.push('the v1 prompt text was left out: place a prompt or editor element for it');
    for (const t of value.timeline ?? []) warnings.push(`timeline command "${t?.command?.op}" at ${t?.timeUs} us was left out`);
    for (const source of value.elements ?? []) {
        const g = source.geometry ?? source;
        const props = source.properties ?? source.props ?? {};
        const activation = source.activation ?? source.events?.activate ?? [];
        const id = `e${source.id}`;
        const starter = starters(source.kind);
        if (!starter) { warnings.push(`${id}: kind "${source.kind}" has no stock op and was left out (import in the catalog vocabulary keeps it)`); continue; }
        const fields = structuredClone(starter.fields);
        const carried = [];
        const put = (name, v, from) => { if (starter.accepts(name)) { fields[name] = v; carried.push(from); } };
        if (typeof props.text === 'string') {
            if (starter.accepts('label')) put('label', props.text, 'text');
            else if (starter.accepts('text')) put('text', props.text, 'text');
            else if (Array.isArray(fields.entries) && fields.entries[0]) { fields.entries[0].label = props.text; carried.push('text'); }
        }
        if (typeof props.value === 'number' && starter.accepts('value')) {
            const span = (props.max ?? 100) - (props.min ?? 0);
            put('value', starter.op === 'progress' && fields.maximum ? Math.round(((props.value - (props.min ?? 0)) / (span || 1)) * fields.maximum) : props.value, 'value');
        }
        if (Array.isArray(props.data) && props.data.every(n => typeof n === 'number') && starter.accepts('data'))
            put('data', props.data.map((y, i, a) => ({x: a.length > 1 ? i / (a.length - 1) : 0, y})), 'data');
        if (typeof props.enabled === 'boolean') put('enabled', props.enabled, 'enabled');
        if (typeof props.active === 'boolean' && starter.accepts('visible')) put('visible', props.active, 'active');
        const dropped = Object.keys(props).filter(k => !carried.includes(k) && !['min', 'max'].includes(k));
        if (dropped.length) warnings.push(`${id}: v1 properties ${dropped.join(', ')} have no direct field and keep the stock look`);
        if (activation.length) warnings.push(`${id}: ${activation.length} v1 activation command(s) were left out`);
        const place = {};
        for (const [k, lo] of [['x', 0], ['y', 0], ['width', 1], ['height', 1]]) {
            const n = g[k];
            place[k] = Number.isInteger(n) ? Math.max(lo, n) : lo;
            if (place[k] !== n) warnings.push(`${id}: ${k} ${JSON.stringify(n)} became ${place[k]}`);
        }
        p.elements.push({id, op: starter.op, name: typeof source.name === 'string' ? source.name : source.kind, ...place, fields, activation: []});
    }
    return {project: validateProject(p), warnings};
}

// A v2 project as it is; a v1 project in the catalog vocabulary when it is in
// the v1 schema's own shape (unless stock is asked for), else translated
// to stock components.
export function importProject(text, starters, {stock = false} = {}) {
    const value = typeof text === 'string' ? JSON.parse(text) : text;
    if (said(value) === V1) {
        if (!stock) { try { return importV1Catalog(value); } catch (e) { if (!/own shape/.test(e.message)) throw e; } }
        return importV1(value, starters);
    }
    return {project: validateProject(structuredClone(value)), warnings: []};
}

export function exportProject(project) { return JSON.stringify(validateProject(project), null, 1) + '\n'; }

export function nextId(project, op) {
    if (isCatalog(project)) {
        for (let i = 1; ; i++) if (!project.elements.some(e => e.id === `e${i}`)) return `e${i}`;
    }
    const base = op.replace(/[^A-Za-z0-9]+/g, '-');
    for (let i = 1; ; i++) if (!project.elements.some(e => e.id === `${base}${i}`)) return `${base}${i}`;
}

// The project history: whole projects as JSON text, so undo restores the
// exact model; selection is not history.
export class History {
    constructor(project, limit = 200) { this.items = [JSON.stringify(project)]; this.at = 0; this.limit = limit; }
    get current() { return JSON.parse(this.items[this.at]); }
    commit(project) {
        const text = JSON.stringify(project);
        if (text === this.items[this.at]) return false;
        this.items.splice(this.at + 1, Infinity, text);
        if (this.items.length > this.limit) this.items.shift();
        this.at = this.items.length - 1;
        return true;
    }
    get canUndo() { return this.at > 0; }
    get canRedo() { return this.at < this.items.length - 1; }
    undo() { if (this.canUndo) this.at--; return this.current; }
    redo() { if (this.canRedo) this.at++; return this.current; }
}

// Starting fields for placed components, read from the catalogue: each
// widget document is played to its sample time and its subject element's
// authored fields are taken as the scene resolved them (expressions become
// their values), with the size of the slot the document gives it. So a
// placed button looks like the catalogue's button, and the look lives in
// the catalogue data, not in code.
import {Playback, documentSize, sampleTimeUs} from './player.mjs';

const STRUCTURE = new Set(['box', 'panel']);

function slotSize(elements, id) {
    for (let e = elements.find(x => x.id === id), depth = 0; e && depth < 8; e = elements.find(x => x.id === e.args.parent), depth++) {
        const item = e.op === 'box' ? e.resolved?.item : null;
        if (item?.columns?.max && item?.rows?.max) return [item.columns.max, item.rows.max];
    }
    return null;
}

// createScene(columns, rows) gives a fresh Scene; entries are catalogue
// entries whose document is inline. Returns {byOp, byKind}: op name, and
// the entry's second tag (the catalog widget kind), to {op, fields, width,
// height, source}.
export async function catalogueStarters(createScene, entries) {
    const byOp = new Map(), byKind = new Map();
    for (const entry of entries) {
        if (entry.family !== 'Widgets' || !(entry.tags ?? []).includes('default') || typeof entry.document !== 'object') continue;
        const doc = entry.document;
        const scene = await createScene(...documentSize(doc));
        try {
            const playback = new Playback(scene, doc);
            const t = sampleTimeUs(doc, null);
            playback.run(t);
            if (t !== null) scene.advance(t);
            const info = scene.info();
            const subject = info.elements.find(e => e.id === 'widget') ?? [...info.elements].reverse().find(e => !STRUCTURE.has(e.op)) ??
                            info.elements[info.elements.length - 1];
            if (!subject) continue;
            const fields = {};
            for (const k of Object.keys(subject.args)) if (k !== 'id' && k !== 'parent' && subject.resolved[k] !== undefined) fields[k] = subject.resolved[k];
            const [width, height] = slotSize(info.elements, subject.id) ?? [24, 3];
            const starter = {op: subject.op, fields, width: Math.min(width, 40), height: Math.min(height, 12), source: entry.id};
            if (!byOp.has(subject.op)) byOp.set(subject.op, starter);
            const kind = entry.tags?.[1];
            if (kind) byKind.set(kind, starter);
        } finally { scene.destroy(); }
    }
    return {byOp, byKind};
}

// What the ops that cannot stand on their fields alone need, as data:
// resources (made as project commands, each under a fresh id the fields
// name as "$<key>"), a parent element the op goes into (wrap, outermost
// first), elements placed inside it (inner), and fields that draw
// something (absent colours are transparent). Ops whose only providers are
// stream callbacks (content, shade) name those: their exports need the
// callback registered (the C program reports it).
const MESH = 'v 0 1 0 0.53 0.84 0.75\nv -1 -1 0 0.91 0.68 0.45\nv 1 -1 0 0.84 0.87 0.9\nv 0 0 1 0.6 0.6 0.9\n' +
             'f 1 2 3\nf 1 2 4\nf 2 3 4\nf 3 1 4\n';
// The cell-art starter spells this word, and its art is as wide as the word.
const ART_WORD = 'ARGAND';
const EMITTER = {capacity: 64, birthsPerTick: 2, periodUs: 50000, lifetimeMinUs: 400000, lifetimeMaxUs: 900000,
                 origin: {min: [12, 4], max: [12, 4]}, velocity: {min: [-8, -4], max: [8, 4]}, birthColor: '#86d5c0', endColor: '#0b1016'};
const ink = (foreground, background = '#18222d') => ({foreground, background});
export const NEEDS = {
    window: {wrap: [{op: 'workspace', fields: {}}], width: 30, height: 9,
             fields: {floating: {x: 1, y: 1, columns: 26, rows: 7},
                      panel: {fill: '#18222d', framed: true, title: {text: 'Window'}, border: ink('#8796a6')}}},
    'window-chrome': {width: 12, height: 1,
                      fields: {controls: [{action: 'close', glyph: 'x', ink: ink('#f18c8c')}, {action: 'minimize', glyph: '-', ink: ink('#d7be7a')},
                                          {action: 'maximize', glyph: '+', ink: ink('#8bcdb5')}], control: {columns: 3, rows: 1}}},
    'modal-layer': {wrap: [{op: 'modal-stack', fields: {settle: true}}], width: 26, height: 8,
                    fields: {bounds: {x: 2, y: 1, columns: 22, rows: 5}},
                    inner: [{op: 'label', fields: {text: 'Modal layer', foreground: '#d6dde6', background: '#18222d'}}]},
    shade: {width: 20, height: 3,
            fields: {shade: {callback: 'window-glass', params: {color: 0x1b2830, alpha: 0.9, lines: ['Shade'], ink: [0xbad9cd], indent: 1}}}},
    content: {width: 20, height: 2, fields: {provider: 'window-glass-content'}},
    'particle-view': {width: 26, height: 9, fields: {emitter: EMITTER, paint: {glyph: '*'}}},
    'particle-effect': {width: 26, height: 9, fields: {emitter: EMITTER, paint: {glyph: '*'}}},
    'cell-art': {width: 12, height: 1,
                 resources: [{key: 'art', op: 'art', fields: {size: {columns: [...ART_WORD].length, rows: 1},
                                                              cells: [...ART_WORD].map(c => [c.codePointAt(0), 0xd6dde6, 0x18222d])}}],
                 fields: {art: '$art'}},
    'model-view': {width: 30, height: 12,
                   resources: [{key: 'mesh', op: 'mesh', fields: {obj: MESH}}],
                   fields: {mesh: '$mesh', draw: 'faces', tint: '#ffffffff', azimuth: 0.7, elevation: 0.35,
                            light: {direction: [0.35, -0.5, -0.8], ambient: 0.3, viewSpace: true}, sample: {mode: 'braille', average: 'linear'},
                            background: '#0b0f16', turnPerSecond: 0.6}},
};

// A placement plan for op: the elements to add (outer wrap first, the op's
// own element, then inner ones), each {op, fields, parent: index | null},
// and the resource commands, with ids drawn from taken (a set of ids in
// use, extended in place). fields is the op's own starting fields.
export function placementPlan(op, fields, needs, taken, base) {
    const fresh = stem => { let i = 1; while (taken.has(`${stem}${i}`)) i++; taken.add(`${stem}${i}`); return `${stem}${i}`; };
    const names = {}, commands = [];
    for (const r of needs?.resources ?? []) names[r.key] = fresh(`${base}-${r.key}`);
    const bind = v => typeof v === 'string' && v.startsWith('$') && names[v.slice(1)] ? names[v.slice(1)]
        : Array.isArray(v) ? v.map(bind) : v && typeof v === 'object' ? Object.fromEntries(Object.entries(v).map(([k, x]) => [k, bind(x)])) : v;
    // A resource may name one made before it (a material inked with a paint).
    for (const r of needs?.resources ?? []) commands.push({op: r.op, id: names[r.key], ...bind(structuredClone(r.fields))});
    const elements = [];
    for (const w of needs?.wrap ?? []) elements.push({op: w.op, fields: structuredClone(w.fields), parent: elements.length ? elements.length - 1 : null});
    const own = elements.length;
    elements.push({op, fields: bind(structuredClone(fields)), parent: own ? own - 1 : null});
    for (const i of needs?.inner ?? []) elements.push({op: i.op, fields: structuredClone(i.fields), parent: own});
    return {elements, commands, own};
}

// The importer's view of a starter: the op, a copy of its fields, and
// whether the op (or the common element fields) has a field of that name.
export function starterFor(starters, help) {
    return kind => {
        const s = starters.byKind.get(kind);
        if (!s) return null;
        const op = help.operations.find(o => o.op === s.op);
        const names = new Set([...(op?.fields ?? []), ...help.commonElementFields].map(f => f.name));
        return {op: s.op, fields: structuredClone(s.fields), accepts: name => names.has(name)};
    };
}

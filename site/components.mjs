// Every component of Argand Stage's shelf as documentation: its looks, each a whole small scene that the SDK made of the
// same starters and packs Argand Stage places, and what the SDK says of the commands they use.
import {readFileSync, readdirSync, rmSync, mkdtempSync, writeFileSync} from 'node:fs';
import {spawnSync} from 'node:child_process';
import {tmpdir} from 'node:os';
import {join, dirname, resolve} from 'node:path';
import {fileURLToPath, pathToFileURL} from 'node:url';

const repo = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const at = (...p) => join(repo, ...p);
const json = (...p) => JSON.parse(readFileSync(at(...p), 'utf8'));
export const PALETTE = 'desert';
const INK = '#120a13';                              // that palette's ground
export const slugOf = name => name.toLowerCase().replaceAll(/[^a-z0-9]+/g, '-');

// What argand-play prints when it is run with `args` and the files in `given` ({name: text}) beside it: the program that
// ARGAND_PLAY names, or its WebAssembly in the host that the pages run it with, which the site's build has put in place.
async function playSays(module, args, given = {}) {
    if (process.env.ARGAND_PLAY) {
        const dir = mkdtempSync(join(tmpdir(), 'argand-docs-'));
        try {
            for (const [name, text] of Object.entries(given)) writeFileSync(join(dir, name), text);
            const ran = spawnSync(process.env.ARGAND_PLAY, args, {cwd: dir, encoding: 'utf8', maxBuffer: 1 << 28});
            if (ran.status) throw new Error(ran.stderr || `argand-play ${args[0]} left with ${ran.status}`);
            return ran.stdout;
        } finally { rmSync(dir, {recursive: true, force: true}); }
    }
    const {App} = await import(pathToFileURL(at('dist-site', 'js', 'host.mjs')).href), {Files} = await import(pathToFileURL(at('dist-site', 'js', 'files.mjs')).href);
    const said = {1: [], 2: []}, files = new Files();
    for (const [name, text] of Object.entries(given)) files.set(`/${name}`, text);
    try {
        await App.start(module, {args: args.map(a => (a in given ? `/${a}` : a)), files, log: (fd, line) => said[fd].push(line)});
    } catch (error) {
        // It prints and ends, where the programs of a page go on: only an end with a status is a failure.
        if (/status (?!0$)/.test(error.message) || !said[1].length) throw new Error(said[2].join('\n') || error.message);
    }
    return said[1].join('\n');
}

// A rule of a pack's component as the trigger that the SDK makes of it when it is placed (src/scene_pack.c).
function triggerOf(root, rule, n, commands) {
    const target = commands.find(c => c.id === rule.target);
    const live = ['event-text', 'event-value', 'event-time'].includes(rule.from), path = `/${root}/rule/${n}`;
    const replaced = value => (live ? {value: path} : value);
    let then;
    if (rule.do === 'hide') then = [{op: 'remove', id: rule.target}];
    else if (rule.do === 'focus') then = [{op: 'focus', id: rule.target}];
    else if (rule.do === 'show') then = [{op: 'batch', unless: rule.target, commands: within(rule.target, commands)}];
    else {
        const [top, ...rest] = rule.field.split('.');
        const set = (value, names) => {
            if (!names.length) return replaced(rule.value);
            const copy = Array.isArray(value) ? [...value] : {...value};
            copy[names[0]] = set(copy[names[0]], names.slice(1));
            return copy;
        };
        then = [{op: target.op, id: target.id, [top]: set(target[top], rest)}];
    }
    const trigger = {op: 'trigger', id: n, source: `/${root}/on`, threshold: 0, event: `/element/${rule.source}/${rule.when}`};
    if (live) Object.assign(trigger, {target: path}, rule.from === 'event-value' ? {valueFrom: 'intentValue'}
        : {expression: rule.from === 'event-text' ? {intentPath: '/text'} : {time: 'us'}});
    return [...(live ? [{op: 'define', path, value: rule.from === 'event-text' ? '' : 0}] : []), {...trigger, commands: then}];
}
// An element and everything inside it, in the order they are made.
function within(id, commands) {
    const ids = new Set([id]);
    return commands.filter(c => c.id === id || (c.parent && ids.has(c.parent) && ids.add(c.id)));
}

// What a scene needs round a component to be looked at: a ground, and a box that holds it at its size in the middle.
// What fills a screen fills this one, and glass, which is a look of what is under it, has something under it.
const FILLS = new Set(['Backgrounds', 'Sky', 'Camera']);
function sceneOf({root, commands, hidden = [], rules = [], size: [w, h]}, {group, resources}) {
    const fills = FILLS.has(group), over = group === 'Effects';
    const columns = fills ? w : Math.max(32, w + 6), rows = fills ? h : Math.max(8, h + 4);
    const fixed = (c, r) => ({columns: {min: c, max: c, bounded: true}, rows: {min: r, max: r, bounded: true}});
    const gone = new Set(hidden.flatMap(id => within(id, commands).map(c => c.id)));
    const isResource = c => resources.has(c.op);
    const steps = [{op: 'panel', id: 'screen', fill: INK}];
    if (over) steps.push(
        {op: 'box', id: 'layers', parent: 'screen', kind: 'stack', item: fixed(columns, rows)},
        {op: 'paint', id: 'dunes', kind: 'palette', field: {pattern: 'plasma', scaleX: 30, scaleY: 12, rotation: 'swing', rotationPeriodUs: 9000000, swingDegrees: 30},
         palette: {colors: ['#ff8b3d', '#f0434f', '#ff5c9e', '#8d5ceb'], address: 'reflect'}},
        {op: 'material', id: 'behind-it', fill: 'dunes', repaintUs: 16666},
        {op: 'panel', id: 'behind', parent: 'layers', material: 'behind-it'});
    if (!fills) steps.push({op: 'box', id: 'middle', parent: over ? 'layers' : 'screen', kind: 'stack', horizontal: 'center', vertical: 'center', item: fixed(w, h)});
    for (const c of commands) {
        if (gone.has(c.id) && !isResource(c)) continue;
        if (c.id !== root) { steps.push(c); continue; }
        const {op, id, ...rest} = c;
        steps.push({op, id, parent: fills ? 'screen' : 'middle', ...rest});
    }
    if (rules.length) {
        steps.push({op: 'define', path: `/${root}/on`, value: 0});
        rules.forEach((rule, i) => steps.push(...triggerOf(root, rule, i + 1, commands)));
    }
    return {columns, rows, steps};
}

// The look a component's page opens with, where it is not the shelf's first.
const FIRST = {'Text reveal': 'comet-stitch', 'Coloured text': 'spectrum', Rule: 'hue-divider', Prompt: 'nebula', Background: 'palette-field', Stars: 'oblique-sky', Weather: 'starburst',
               Surface: 'interference-tide-band', Particles: 'drift', Haze: 'haze-plate-aurora-ground', 'Camera flight': 'barrel-roll', Window: 'sky-window', 'Window opening': 'petal-small-window',
               Spinner: 'working', Glass: 'frame', 'Departures board': 'cell', Button: 'transport', 'Scatter plot': 'scatter-drifting', Checkbox: 'settings-list'};

// {components: [{name, slug, group, what, looks: [{name, title, columns, rows, steps, atUs, from}]}], vocabulary: {op: ...}}
export async function readComponents(wasm = at('dist-site', 'wasm', 'play.wasm')) {
    const module = process.env.ARGAND_PLAY ? null : new WebAssembly.Module(readFileSync(wasm));
    const said = JSON.parse(await playSays(module, ['--vocabulary']));
    const vocabulary = Object.fromEntries(said.operations.map(op => [op.op, op]));
    const resources = new Set(said.operations.filter(op => op.kind === 'resource').map(op => op.op));
    const packs = {};
    for (const file of readdirSync(at('packs')).filter(f => f.endsWith('.json') && f !== 'components.json')) {
        const source = readFileSync(at('packs', file), 'utf8'), pack = JSON.parse(source);
        const entries = JSON.parse(await playSays(module, ['--expand', 'pack.json', '*', 'ID-', PALETTE], {'pack.json': source}));
        for (const [i, entry] of entries.entries())
            packs[`${pack.name}/${entry.component}`] = {...entry, preview: pack.components[i].preview, title: pack.components[i].title};
    }
    // Argand Stage's starters are the same thing written shorter: one element and the parts it names. As a pack they are
    // expanded by the same code.
    const control = {normal: {foreground: '$text', background: '$raised'}, focused: {foreground: '$ink', background: '$c'}, engaged: {foreground: '$ink', background: '$b'}};
    const starters = json('apps', 'studio', 'starters.json');
    const spelled = value => JSON.parse(JSON.stringify(value).replaceAll('"$control"', JSON.stringify(control)));
    const made = {format: 'argand.pack.v1', name: 'starters', version: '1.0.0', title: 'Starters', description: 'Argand Stage\'s starters.',
        components: starters.map((s, i) => ({name: `s${i}`, title: s.label, description: s.hint, size: [s.width, s.height],
            commands: spelled([...(s.parts ?? []).filter(c => resources.has(c.op)), {op: s.op, id: '$id', ...s.fields}, ...(s.parts ?? []).filter(c => !resources.has(c.op))])}))};
    const expanded = JSON.parse(await playSays(module, ['--expand', 'pack.json', '*', 'ID-', PALETTE], {'pack.json': JSON.stringify(made)}));
    starters.forEach((s, i) => { packs[`starter/${s.label}`] ??= {...expanded[i], title: s.label}; });

    const components = json('packs', 'components.json').components.map(c => {
        const used = new Set();
        const looks = c.looks.flatMap(look => [look, ...(look.settings ?? []).map(s => ({...s, name: `${look.name}: ${s.name.toLowerCase()}`}))]).map(look => {
            const key = look.from.starter ? `starter/${look.from.starter}` : `${look.from.pack}/${look.from.entry}`;
            const entry = packs[key];
            if (!entry) throw new Error(`packs/components.json: ${c.name} has a look from ${key}, which is not there`);
            let slug = slugOf(look.name);
            while (used.has(slug)) slug += '-2';
            used.add(slug);
            // Names in the code are the look's own.
            const named = JSON.parse(JSON.stringify(entry).replaceAll('ID-', slug.slice(0, 24).replace(/-$/, '')));
            return {name: look.name, slug, atUs: entry.preview?.atUs ?? 1500000,
                    ...(look.from.pack && {pack: look.from.pack, entry: look.from.entry}),
                    title: look.name, ...sceneOf(named, {group: c.group, resources})};
        });
        const first = FIRST[c.name] ? looks.findIndex(l => l.slug === FIRST[c.name]) : 0;
        if (first < 0) throw new Error(`${c.name} has no look ${FIRST[c.name]}`);
        looks.unshift(...looks.splice(first, 1));
        return {name: c.name, slug: slugOf(c.name), group: c.group, what: c.what, words: c.words, looks};
    });
    return {components, vocabulary};
}

// ---- what the page says of it ---------------------------------------------

const e = s => String(s).replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;').replace(/"/g, '&quot;');

// The commands a component is made of, the most its own first; a box, a panel or a label only where it is nothing else.
const PLAIN = new Set(['box', 'panel', 'label']);
export function commandsOf(component, vocabulary) {
    const seen = new Map();
    for (const look of component.looks)
        for (const op of new Set(look.steps.filter(s => !['screen', 'middle', 'layers', 'dunes', 'behind-it', 'behind'].includes(s.id)).map(s => s.op)))
            if (vocabulary[op]?.kind === 'element') seen.set(op, (seen.get(op) ?? 0) + 1);
    const own = [...seen].filter(([op]) => !PLAIN.has(op)), all = own.length ? own : [...seen];
    return all.sort((a, b) => b[1] - a[1]).filter(([, n], i) => !i || n * 4 >= component.looks.length).slice(0, 3).map(([op]) => op);
}

function takes(field) {
    const many = field.list ? 'list of ' : '';
    if (field.choices?.length) return `${many}${field.choices.map(c => `<code>${e(c)}</code>`).join(' ')}`;
    const range = field.minimum !== undefined && field.maximum !== undefined && field.maximum < 1e6 && field.maximum > -1e6 && field.minimum > -1e6
        ? `, ${field.minimum} to ${field.maximum}` : '';
    return `${many}${e(field.type)}${range}`;
}
const row = (field, prefix = '') => `<tr><td><code>${e(prefix + field.name)}</code></td><td>${takes(field)}${field.default !== undefined ? `<br>at first <code>${e(JSON.stringify(field.default))}</code>` : ''}</td><td>${e(field.help ?? '')}</td></tr>`;
const HEAD = '<thead><tr><th>Setting</th><th>Takes</th><th>What it does</th></tr></thead>';
// A setting that is an object opens into its own table.
function inside(field, prefix) {
    if (!field.fields?.length) return '';
    const name = `${prefix}${field.name}${field.list ? '[]' : ''}.`;
    return `<details><summary><code>${e(prefix + field.name)}</code> ${field.fields.length} settings</summary><div class="table"><table>${HEAD}<tbody>${field.fields.map(f => row(f, name)).join('')}</tbody></table></div>${
        field.fields.map(f => inside(f, name)).join('')}</details>`;
}
export function settings(op) {
    const names = (op.realizes ?? []).map(c => `<code>${e(c)}</code>`), last = names.pop();
    const calls = last ? `<p>Its C ${names.length ? 'functions are' : 'function is'} ${names.length ? `${names.join(', ')} and ` : ''}${last}.</p>` : '';
    const needed = op.fields.filter(f => f.required).map(f => f.name);
    return `<h3 id="${e(op.op)}"><code>${e(op.op)}</code></h3><p>${e(op.help)}${needed.length ? ` It needs ${needed.map(n => `<code>${e(n)}</code>`).join(' and ')}.` : ''}</p>${calls}
<div class="table"><table>${HEAD}<tbody>${op.fields.map(f => row(f)).join('')}</tbody></table></div>${op.fields.map(f => inside(f, '')).join('\n')}`;
}

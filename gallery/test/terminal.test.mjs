// The terminal Gallery (gallery/native, argand-gallery) headless and on a
// real pseudoterminal.
//
// Headless: one process walks the whole catalogue with real input, as a
// person would: Ctrl+F, the entry's id typed into the search editor, Enter,
// Down through the matches to the entry, Ctrl+G and a time typed into the
// go-to box, Enter; then a dump. Every entry with a check, at every sample
// time, is reached that way, each opened after another entry (so state an
// example keeps between scenes would show), and the scene region of the
// dump must equal the native runner (scene_json or catalog_run) for the
// same document and time, cell for cell. Then a live run: play from half a
// second before a sample time, pause at it, and compare there too.
//
// On a terminal: terminal_pty.py runs the program on a pty through the
// SDK's POSIX host and sends a key, an SGR mouse click and a resize.
//
// ARGAND_TERMINAL_GALLERY names the program (default
// build-terminal/argand-gallery, built by tools/gallery/build.mjs native).
import {test} from 'node:test';
import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {existsSync, mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {nativeDump} from './compare.mjs';
import {paths} from './paths.mjs';

const {repo, runners, terminal} = paths();
const catalogue = JSON.parse(readFileSync(join(repo, 'gallery', 'catalogue.json'), 'utf8'));
const scratch = mkdtempSync(join(tmpdir(), 'argand-terminal-'));
process.on('exit', () => rmSync(scratch, {recursive: true, force: true}));
const SIZE = '210x62';
const CTRL = 4;
const missing = !existsSync(terminal) && `no terminal Gallery at ${terminal}: run node tools/gallery/build.mjs native`;

// The entries the search shows for a query, as the program filters them:
// every term in the id, title, family, description and tags.
function matches(query) {
    const terms = query.toLowerCase().split(/\s+/).filter(Boolean);
    return catalogue.entries.filter(e => {
        const hay = [e.id, e.title, e.family, e.description ?? '', ...(e.tags ?? [])].join(' ').toLowerCase();
        return terms.every(t => hay.includes(t));
    });
}

// The list keeps the open entry selected when the search shows it, so the
// keys move from there; otherwise Down selects the first match.
let open = catalogue.entries[0].id;
function reach(entry) {
    const shown = matches(entry.id);
    const at = shown.findIndex(e => e.id === entry.id), from = shown.findIndex(e => e.id === open);
    open = entry.id;
    const moves = from < 0 ? Array(at + 1).fill({key: 'Down'}) : Array(Math.abs(at - from)).fill({key: at > from ? 'Down' : 'Up'});
    return [{key: 'f', modifiers: CTRL}, ...Array(64).fill({key: 'Backspace'}), {text: entry.id}, {key: 'Enter'}, ...moves];
}
const goTo = ms => [{key: 'g', modifiers: CTRL}, {text: String(ms)}, {key: 'Enter'}];

function run(script, name) {
    const file = join(scratch, `${name}.json`);
    writeFileSync(file, JSON.stringify(script));
    execFileSync(terminal, ['--script', file, '--size', SIZE], {stdio: ['ignore', 'pipe', 'pipe'], maxBuffer: 1 << 26});
}

// The scene region of a dump in the entry's dump style, as "x y scalar fg bg" lines.
function region(dumpPath) {
    const r = JSON.parse(readFileSync(`${dumpPath}.json`, 'utf8'));
    const [vx, vy, vw, vh] = r.view, [sw, sh] = r.scene;
    const cells = new Map();
    for (const line of readFileSync(dumpPath, 'utf8').trimEnd().split('\n')) {
        const [x, y, s, f, b, lead] = line.split('\t').map(Number);
        cells.set(`${x},${y}`, [s, f, b, lead]);
    }
    return {report: r, cell: (x, y, style) => {
        if (x >= vw || y >= vh || x >= sw || y >= sh) return null;
        const [s, f, b, lead] = cells.get(`${vx + x},${vy + y}`);
        return style === 'lead' && !lead ? [32, b, b] : [s, f, b];
    }};
}

function compare(entry, ms, dumpPath) {
    const {report, cell} = region(dumpPath);
    assert.equal(report.entry, entry.id, `the search and list reached ${entry.id}`);
    assert.equal(report.timeUs, ms * 1000, `${entry.id}: the scene is at ${ms} ms`);
    assert.equal(report.failures, 0, `${entry.id}: no step failed (${report.error})`);
    const [vw, vh] = [report.view[2], report.view[3]];
    assert.ok(vw >= report.scene[0] && vh >= report.scene[1], `${entry.id}: the view shows the whole ${report.scene} scene (view ${vw}x${vh})`);
    let cells = 0;
    const differ = [];
    for (const line of nativeDump(runners, repo, entry, ms, scratch).trimEnd().split('\n')) {
        const [x, y, s, f, b] = line.split(/\s+/).map(Number);
        const got = cell(x, y, entry.check.dumpStyle);
        cells++;
        if (!got || got[0] !== s || got[1] !== f || got[2] !== b) differ.push([x, y, [s, f, b], got]);
    }
    assert.equal(differ.length, 0, `${entry.id} at ${ms} ms: ${differ.length} of ${cells} cells differ, first ${JSON.stringify(differ.slice(0, 3))}`);
    return cells;
}

const checked = catalogue.entries.filter(e => e.check);

test('every entry, reached by search and the list, shows the native runner\'s cells in its scene region', {skip: missing}, () => {
    open = catalogue.entries[0].id;
    // Start on a simulation entry, so the first entry checked opens after one.
    const script = [...reach(catalogue.entries.find(e => e.id === 'scene-surface-foam')), {key: 'p', modifiers: CTRL}, {wait: 200},
                    {key: 'p', modifiers: CTRL}];
    const dumps = [];
    for (const entry of checked)
        for (const ms of entry.check.samplesMs) {
            const path = join(scratch, `${entry.id}-${ms}.tsv`);
            script.push(...reach(entry), ...goTo(ms), {dump: path});
            dumps.push([entry, ms, path]);
        }
    run(script, 'walk');
    let cells = 0;
    for (const [entry, ms, path] of dumps) cells += compare(entry, ms, path);
    console.log(`# terminal Gallery: ${checked.length} entries, ${dumps.length} renders reached by search and list, ${cells} scene cells equal to the native runner`);
});

test('playing on the clock lands on the runner\'s cells', {skip: missing}, () => {
    open = catalogue.entries[0].id;
    const picks = ['scene-weather-rain-threads', 'scene-surface-float', 'scene-prompt-typing', 'widget-cursor-active', 'scene-sky-stars',
                   'catalog-effects-weather-wire-rain'].map(id => checked.find(e => e.id === id)).filter(Boolean);
    const script = [], dumps = [];
    for (const entry of picks) {
        const ms = entry.check.samplesMs.at(-1);
        const path = join(scratch, `live-${entry.id}.tsv`);
        script.push(...reach(entry), ...goTo(ms - 500), {key: 'p', modifiers: CTRL}, {wait: 250}, {wait: 250}, {key: 'p', modifiers: CTRL}, {dump: path});
        dumps.push([entry, ms, path]);
    }
    run(script, 'live');
    const out = [];
    for (const [entry, ms, path] of dumps) {
        const {report} = region(path);
        assert.equal(report.playing, false);
        out.push(`${entry.id}@${ms}: ${compare(entry, ms, path)} cells`);
    }
    console.log(`# terminal Gallery, played 500 ms on its clock and paused: ${out.join(', ')}`);
});

test('a live edit goes to the scene as a command and changes the render', {skip: missing}, () => {
    open = catalogue.entries[0].id;
    const entry = checked.find(e => e.id === 'widget-progress-default');
    const before = join(scratch, 'edit-before.tsv'), after = join(scratch, 'edit-after.tsv');
    // the parameters list: Tab from the list; the subject element's fields, then the values
    run([...reach(entry), {dump: before}, {key: 'Tab'}, {key: 'End'}, {key: 'Enter'}, ...Array(8).fill({key: 'Backspace'}),
         {text: '0.9'}, {key: 'Enter'}, {dump: after}], 'edit');
    const a = JSON.parse(readFileSync(`${before}.json`, 'utf8')), b = JSON.parse(readFileSync(`${after}.json`, 'utf8'));
    assert.equal(b.fields['/value'], '0.9', 'the value row shows the edited value');
    assert.match(b.message, /"op":"set","path":"\/value","value":0\.9/, 'the edit was sent as a set command');
    assert.notEqual(a.fields['/value'], b.fields['/value']);
    assert.notEqual(readFileSync(before, 'utf8'), readFileSync(after, 'utf8'), 'the scene region changed');
    console.log(`# terminal Gallery: ${b.message}`);
});

test('the program runs on a real terminal through the POSIX host', {skip: missing}, () => {
    open = catalogue.entries[0].id;
    const out = execFileSync('python3', [join(repo, 'gallery', 'test', 'terminal_pty.py'), terminal], {encoding: 'utf8', timeout: 300000});
    console.log(out.trim().split('\n').map(l => `# ${l}`).join('\n'));
    assert.match(out, /PASS/);
});

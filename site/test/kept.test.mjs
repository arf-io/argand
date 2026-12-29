// Which directories a page keeps in the browser's storage, and that the journal's files survive a reload.
import test from 'node:test';
import assert from 'node:assert/strict';
import {copyFileSync, mkdtempSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {pathToFileURL} from 'node:url';

// host.mjs imports canvas.mjs, glyphs.mjs and its tables, which the build copies beside it from gallery/web/: do the same.
const here = new URL('.', import.meta.url).pathname;
const folder = mkdtempSync(join(tmpdir(), 'kept-'));
for (const name of ['host.mjs', 'programs.mjs', 'files.mjs']) copyFileSync(join(here, '../src/js', name), join(folder, name));
for (const name of ['canvas.mjs', 'glyphs.mjs', 'glyph-geometry.mjs', 'painter.mjs', 'clipboard.mjs', 'keys.mjs', 'links.mjs', 'pointers.mjs']) copyFileSync(join(here, '../../gallery/web', name), join(folder, name));
const {Files, keptDirectories} = await import(pathToFileURL(join(folder, 'host.mjs')).href);

test('Argand Stage keeps its library, and the Gallery keeps the journal and nothing else', () => {
    assert.deepEqual(keptDirectories('studio', {}), ['/library', '/tdfiglet']);
    assert.deepEqual(keptDirectories('studio', {models: 'model-file'}), ['/library', '/tdfiglet', '/models']);
    assert.deepEqual(keptDirectories('gallery', {}), ['/journal', '/gallery']);
    assert.deepEqual(keptDirectories('gallery', {models: 'x'}), ['/journal', '/gallery']);
    assert.deepEqual(keptDirectories('kit', {}), []);
});

// A browser's storage of the files under a directory, with the real Files class on a localStorage that holds strings.
test('a page that keeps /journal writes its files into storage and finds them again after a reload', async () => {
    const store = new Map();
    globalThis.indexedDB = undefined;     // no IndexedDB: the fallback to localStorage is the one a node run can reach
    globalThis.localStorage = {
        get length() { return store.size; }, key: i => [...store.keys()][i] ?? null,
        getItem: k => store.get(k) ?? null, setItem: (k, v) => { store.set(k, String(v)); }, removeItem: k => { store.delete(k); },
    };
    const warn = console.warn;
    console.warn = () => {};
    try {
        const first = new Files();
        await first.persist(...keptDirectories('gallery', {}));
        const page = new TextEncoder().encode('A line for the 14th.\n');
        first.dirs.add('/journal');
        first.set('/journal/2026-03-14.txt', page);
        first.keep('/journal/2026-03-14.txt', page);
        first.keep('/elsewhere/2026-03-14.txt', page);                       // not under a kept directory: not kept
        assert.deepEqual([...store.keys()], ['argand-file:/journal/2026-03-14.txt']);
        const second = new Files();
        await second.persist(...keptDirectories('gallery', {}));
        assert.equal(second.dirs.has('/journal'), true);
        assert.equal(new TextDecoder().decode(second.get('/journal/2026-03-14.txt')), 'A line for the 14th.\n');
        assert.equal(second.get('/elsewhere/2026-03-14.txt'), undefined);
    } finally {
        console.warn = warn;
        delete globalThis.localStorage;
        delete globalThis.indexedDB;
    }
});

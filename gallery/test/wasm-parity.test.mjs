// The WASM module renders every catalogue entry byte for byte as the
// native scene-json runner does: same document, same sample time, same dump
// style, compared on every cell's x, y, scalar, fg and bg.
//
//   node --test gallery/test/*.test.mjs
//
// ARGAND_GALLERY_WASM: the module (default build-gallery/wasm/argand.wasm)
// SCENE_JSON_DIR: the native runners (default build-scene), built from
// examples/scene-json against a native install (tools/gallery/build.mjs native).
import {test} from 'node:test';
import assert from 'node:assert/strict';
import {mkdtempSync, readFileSync, rmSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {compileArgand, Scene} from '../web/argand.mjs';
import {catalogSeed, documentSize, playDocument} from '../web/player.mjs';
import {differing, nativeDump} from './compare.mjs';
import {paths} from './paths.mjs';

const {repo, wasm, runners} = paths();
const catalogue = JSON.parse(readFileSync(join(repo, 'gallery', 'catalogue.json'), 'utf8'));
const module = await compileArgand(readFileSync(wasm));
const scratch = mkdtempSync(join(tmpdir(), 'argand-parity-'));
process.on('exit', () => rmSync(scratch, {recursive: true, force: true}));

const native = (entry, timeMs) => nativeDump(runners, repo, entry, timeMs, scratch);

export async function wasmDump(entry, timeMs) {
    const doc = JSON.parse(readFileSync(join(repo, entry.document), 'utf8'));
    const [columns, rows] = documentSize(doc);
    const scene = await Scene.create(module, columns, rows, {catalog: catalogSeed(doc)});
    try {
        const playback = playDocument(scene, doc, {timeMs});
        const failed = playback.log.filter(r => !r.ok);
        return {tsv: scene.render().tsv(entry.check.dumpStyle), failed};
    } finally { scene.destroy(); }
}

let compared = 0, cells = 0;
for (const entry of catalogue.entries) {
    if (!entry.check) continue;
    test(`${entry.id} renders the native runner's cells`, async () => {
        assert.ok(entry.check.samplesMs.length >= 2, 'at least two sample times');
        for (const t of entry.check.samplesMs) {
            const {tsv, failed} = await wasmDump(entry, t);
            const d = differing(native(entry, t), tsv);
            assert.deepEqual(failed, [], `steps failed at ${t} ms`);
            assert.equal(d.differing.length, 0, `${entry.id} at ${t} ms: ${d.differing.length} of ${d.cells} cells differ, ` +
                         `first ${JSON.stringify(d.first)}`);
            compared++;
            cells += d.cells;
        }
    });
}
// The catalogue's own commands do not cover everything yet. Where some are refused, or nothing at all is drawn, a visitor
// reads it beside the screen, and no longer than it is so. Two have every command taken: the water of one is not drawn, and
// the reader of the other does not open.
const SAYS = /does not draw|cannot draw|refuses/, TAKEN = ['catalog-atlas-flow', 'catalog-atlas-reader'];
for (const entry of catalogue.entries) test(`${entry.id}: its description says what is missing`, async () => {
    const doc = JSON.parse(readFileSync(join(repo, entry.document), 'utf8')), [columns, rows] = documentSize(doc);
    const scene = await Scene.create(module, columns, rows, {catalog: catalogSeed(doc)});
    try {
        const refused = playDocument(scene, doc, {timeMs: entry.timeline.endUs / 1000}).log.filter(r => !r.ok);
        const empty = new Set(scene.render().tsv('lead').trim().split('\n').map(row => row.split('\t').slice(2).join())).size === 1;
        if (refused.length || empty) assert.match(entry.description, SAYS, refused[0]?.error ?? 'the screen is empty');
        else if (!TAKEN.includes(entry.id)) assert.doesNotMatch(entry.description, SAYS, 'every command is taken and the screen is not empty');
    } finally { scene.destroy(); }
});
test('summary', {concurrency: false}, () => {
    console.log(`# ${compared} renders, ${cells} cells, byte-identical to the native runner`);
});

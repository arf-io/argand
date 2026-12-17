// The Workshop in headless Chrome: every element op of the registry placed
// from the palette with real clicks (each with what it needs: resources,
// a parent element) and edited through the generated inspector, exported
// as TypeScript and as C and both compared with the page's cells; and the
// three catalog projects (argand.project.v1, as the v1 presets
// are written) opened in the catalog vocabulary, edited and round-tripped.
//
// CHROME names the browser; without one the tests are skipped and say so.
import {test} from 'node:test';
import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {copyFileSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {pathToFileURL} from 'node:url';
import {chromePath, launch} from '../../tools/gallery/chrome.mjs';
import {callbacksUsed} from '../web/codegen.mjs';
import {compileProject, subtree} from '../web/project.mjs';
import {differing} from './compare.mjs';
import {paths} from './paths.mjs';

const {repo, install, dist, wasm} = paths();
const scratch = mkdtempSync(join(tmpdir(), 'argand-workshop-'));
process.on('exit', () => rmSync(scratch, {recursive: true, force: true}));
let chrome = null;
try { chrome = chromePath(); } catch { chrome = null; }
const skip = !chrome && 'no Chrome on this machine';

async function workshopPage(browser) {
    const page = await browser.page();
    await page.goto(pathToFileURL(join(dist, 'Argand-Workshop.html')).href);
    return page;
}
// Text nodes that are only "null", "undefined" or "false": a value that should have been left out was turned into words.
const strayText = page => page.evaluate(`(() => {
    const walk = document.createTreeWalker(document.body, NodeFilter.SHOW_TEXT), found = [];
    for (let n; (n = walk.nextNode());)
        if (/^(?:null|undefined|false)+$/.test(n.textContent.trim())) found.push((n.parentElement.closest('[id]')?.id ?? n.parentElement.tagName) + ': ' + n.textContent.trim());
    return found; })()`);
const click = (page, selector, text) => page.evaluate(`[...document.querySelectorAll(${JSON.stringify(selector)})].find(b => b.textContent === ${JSON.stringify(text)}).click()`);

function runTypeScript(files, name) {
    const dir = join(scratch, name);
    mkdirSync(dir, {recursive: true});
    for (const [file, text] of Object.entries(files)) writeFileSync(join(dir, file), text);
    copyFileSync(wasm, join(dir, 'argand.wasm'));
    execFileSync(process.execPath, [join(dir, 'main.ts'), '--dump', join(dir, 'cells.tsv')], {stdio: 'pipe'});
    return readFileSync(join(dir, 'cells.tsv'), 'utf8');
}

function runC(files, name) {
    const dir = join(scratch, name);
    mkdirSync(dir, {recursive: true});
    for (const [file, text] of Object.entries(files)) writeFileSync(join(dir, file), text);
    execFileSync('cmake', ['-S', dir, '-B', join(dir, 'build'), `-DCMAKE_PREFIX_PATH=${install}`], {stdio: 'pipe'});
    execFileSync('cmake', ['--build', join(dir, 'build')], {stdio: 'pipe'});
    const binary = join(dir, 'build', files['CMakeLists.txt'].match(/add_executable\((\w+)/)[1]);
    execFileSync(binary, ['--dump', join(dir, 'cells.tsv')], {stdio: 'pipe'});   // throws on a non-zero exit
    return readFileSync(join(dir, 'cells.tsv'), 'utf8');
}

test('every element op is placed from the palette, edited in the inspector and exported', {skip}, async () => {
    const browser = await launch({width: 1600, height: 1000});
    try {
        const page = await workshopPage(browser);
        const settle = () => page.evaluate('workshop.settled()');
        const palette = await page.evaluate('workshop.palette()');
        const ops = await page.evaluate(`workshop.workshop.elementOps.map(o => o.op)`);
        assert.equal(palette.length, ops.length, 'the palette lists every element op of the registry');
        assert.deepEqual(palette.filter(p => !p.ok).map(p => `${p.op}: ${p.reason}`), [], 'every op can be placed');
        const helped = palette.filter(p => p.needs.length).map(p => `${p.op} (${p.needs.join(', ')})`);

        // a new, larger project, through the Project tab
        await click(page, '#workshop-project button', 'New');
        await page.waitFor('workshop.project().elements.length === 0');
        await settle();
        for (const [label, value] of [['columns', 160], ['rows', 64]]) {
            await page.evaluate(`(() => { const i = [...document.querySelectorAll('#workshop-project label')].find(l => l.firstChild.textContent === '${label}')
                .querySelector('input'); i.value = '${value}'; i.dispatchEvent(new Event('change')); })()`);
            await settle();
        }
        assert.deepEqual((await page.evaluate('workshop.project()')).viewport, {columns: 160, rows: 64});

        const edited = [];
        for (const p of palette) {
            const before = (await page.evaluate('workshop.project()')).elements.length;
            await click(page, '.palette-list button', p.op);
            await page.waitFor(`workshop.project().elements.length > ${before}`, 120000);
            await settle();
            const id = await page.evaluate('workshop.workshop.selected');
            const element = (await page.evaluate('workshop.project()')).elements.find(e => e.id === id);
            assert.equal(element?.op, p.op, `${p.op} was placed and selected`);
            assert.deepEqual(await strayText(page), [], `${p.op}: the page shows no left-out value as words`);
            // one field through the generated inspector: the common "enabled" box
            await page.evaluate(`(() => { const f = [...document.querySelectorAll('#workshop-element .field')].filter(f => !f.closest('details'))
                .find(f => f.querySelector('label')?.textContent === 'enabled');
                const box = f.querySelector('input[type=checkbox]'); box.checked = !box.checked; box.dispatchEvent(new Event('change')); })()`);
            await page.waitFor(`workshop.project().elements.find(e => e.id === ${JSON.stringify(id)}).fields.enabled !== undefined`, 120000);
            await settle();
            edited.push(id);
        }
        const project = await page.evaluate('workshop.project()');
        assert.deepEqual([...new Set(project.elements.map(e => e.op))].filter(op => ops.includes(op)).sort(), [...ops].sort(), 'every op is in the project');
        assert.equal(edited.length, ops.length);
        const cells = await page.evaluate('workshop.cells()');

        // TypeScript: the whole project, every callback included (the module has them)
        const ts = differing(runTypeScript(await page.evaluate(`workshop.files('typescript')`), 'all-ts'), cells);
        assert.equal(ts.differing.length, 0, `TypeScript export: ${ts.differing.length} of ${ts.cells} cells differ`);

        // C: the installed SDK registers only its stock callbacks, so the ops
        // whose only providers are stream callbacks are left out and callback
        // fields are removed, as the Workshop's demo does; the rest must match
        // exactly.
        const help = await page.evaluate('workshop.workshop.help');
        const names = new Set(help.callbacks.map(c => c.name));
        const named = v => typeof v === 'string' ? names.has(v) : v?.callback ? names.has(v.callback) : false;
        const callbackOnly = project.elements.filter(e => ['content', 'shade'].includes(e.op));
        const drop = new Set(callbackOnly.flatMap(e => subtree(project, e.id).map(x => x.id)));
        const stock = structuredClone(project);
        stock.elements = stock.elements.filter(e => !drop.has(e.id));
        for (const e of stock.elements) for (const [k, v] of Object.entries(e.fields)) if (named(v)) delete e.fields[k];
        assert.deepEqual(callbacksUsed(compileProject(stock), help), []);
        assert.ok(await page.evaluate(`workshop.apply(${JSON.stringify(stock)})`), 'the stock project applies');
        await settle();
        const c = differing(runC(await page.evaluate(`workshop.files('c')`), 'stock-c'), await page.evaluate('workshop.cells()'));
        assert.equal(c.differing.length, 0, `C export: ${c.differing.length} of ${c.cells} cells differ`);
        const ops37 = new Set(stock.elements.map(e => e.op));
        assert.deepEqual(page.logs.filter(l => l.startsWith('exception')), []);
        console.log(`# Workshop palette: ${palette.length} of ${palette.length} ops placed by click and edited in the inspector; ` +
                    `placed with what they need: ${helped.join('; ')}`);
        console.log(`# exports: TypeScript of all ${ops.length} ops equals the page on ${ts.cells} cells; ` +
                    `C of the ${[...ops37].filter(op => ops.includes(op)).length} ops that need no stream callback equals it on ${c.cells} cells ` +
                    `(${callbackOnly.map(e => e.op).join(', ')} draw only with a stream callback)`);
    } finally { await browser.close(); }
});

test('the v1 projects open unchanged in the catalog vocabulary, edit, and round-trip', {skip}, async () => {
    const browser = await launch({width: 1600, height: 1000});
    try {
        const page = await workshopPage(browser);
        const settle = () => page.evaluate('workshop.settled()');
        const shows = [];
        for (const id of ['signal-desk', 'flight-deck', 'tidal-console']) {
            const file = join(repo, 'gallery', 'test', 'projects', `catalog-${id}.v1.json`);
            const text = readFileSync(file, 'utf8');
            const {root} = await page.call('DOM.getDocument', {depth: -1});
            const {nodeId} = await page.call('DOM.querySelector', {nodeId: root.nodeId, selector: '#import-file'});
            await page.call('DOM.setFileInputFiles', {nodeId, files: [file]});
            await page.waitFor(`workshop.project().vocabulary === 'catalog' && workshop.project().name === ${JSON.stringify(JSON.parse(text).name)}`, 120000);
            await settle();
            const project = await page.evaluate('workshop.project()');
            assert.equal(project.elements.length, JSON.parse(text).elements.length, `${id}: every element was kept`);
            assert.equal(await page.evaluate('workshop.exportV1Text()'), text, `${id}: exported as v1 it is the file it was`);
            const steps = JSON.parse(readFileSync(join(repo, 'catalog', 'scenes', `projects-${id}.json`), 'utf8')).steps;
            assert.deepEqual(compileProject(project).steps, steps, `${id}: it compiles to the v1 command sequence`);
            if (id === 'signal-desk') {
                await click(page, '[role=tab]', 'Code');
                await click(page, '[aria-label=Language] button', 'Go');
                const error = await page.evaluate(`document.getElementById('workshop-export-error').textContent`);
                assert.match(error, /catalog command vocabulary/);
                assert.equal(await page.evaluate(`document.activeElement.textContent`), 'Go');
                await click(page, '[aria-label=Language] button', 'TypeScript');
                assert.ok(await page.evaluate(`document.querySelector('[aria-label=Files]').textContent.includes('main.ts')`));
                assert.ok(await page.evaluate(`![...document.querySelector('[aria-label=Language]').parentElement.childNodes]
                    .some(node => node.nodeType === Node.TEXT_NODE && node.textContent === 'null')`));
            }
            const rejected = await page.evaluate('workshop.rejected()');
            const before = await page.evaluate('workshop.cells()');

            // edit: move an element with the arrow key, and the background through the Project tab
            const e = project.elements.find(x => x.op === 'button');
            await page.evaluate(`workshop.select(${JSON.stringify(e.id)})`);
            await page.evaluate(`document.querySelector('.stage-input').focus()`);
            await page.key('keyDown', {key: 'ArrowRight', code: 'ArrowRight', windowsVirtualKeyCode: 39});
            await page.key('keyUp', {key: 'ArrowRight', code: 'ArrowRight', windowsVirtualKeyCode: 39});
            await settle();
            assert.equal((await page.evaluate('workshop.project()')).elements.find(x => x.id === e.id).x, e.x + 1, `${id}: ${e.id} moved`);
            // the catalog commands' own environment (the catalog's default world's is replaced by it)
            const commands = structuredClone(project.commands);
            const env = commands.find(c => c.op === 'environment');
            env.background = 0x203040;
            await page.evaluate(`(() => { const a = document.querySelector('#workshop-project textarea[aria-label="Scene commands"]');
                a.value = ${JSON.stringify(JSON.stringify(commands))}; a.dispatchEvent(new Event('change')); })()`);
            await page.waitFor(`workshop.project().commands.find(c => c.op === 'environment').background === ${0x203040}`, 60000);
            await settle();
            const after = await page.evaluate('workshop.cells()');
            assert.notEqual(after, before, `${id}: the edited background is drawn`);
            assert.ok(after.includes(`\t${0x203040}\n`), `${id}: in the edited colour`);
            const exported = await page.evaluate('workshop.exportText()');
            const r = await page.evaluate(`workshop.importText(${JSON.stringify(exported)})`);
            assert.ok(r.ok, `${id}: the exported v2 project imports`);
            await settle();
            assert.equal(await page.evaluate('workshop.exportText()'), exported, `${id}: and is the same project`);
            assert.equal(await page.evaluate('workshop.cells()'), after, `${id}: drawn the same`);
            const lit = before.trimEnd().split('\n').filter(l => l.split('\t')[2] !== '32').length;
            shows.push(`${id}: ${rejected.length} catalog steps rejected so far (first: ${rejected[0]?.op} ${rejected[0]?.error}), ${lit} glyph cells drawn`);
        }
        assert.deepEqual(page.logs.filter(l => l.startsWith('exception')), []);
        console.log(`# catalog projects: ${shows.join('; ')}`);
    } finally { await browser.close(); }
});

// The SDK's own enumeration of its stock effects, by the family names the
// Workshop's shelf uses (gallery/web/effects.mjs).
const ENUMERATE = `#include <argand/pattern_material.h>
#include <argand/prompt_material.h>
#include <argand/sky.h>
#include <argand/stage_background.h>
#include <argand/stage_look.h>
#include <argand/text_transition.h>
#include <argand/weather.h>
#include <argand/widget_look.h>
#include <argand/window_background.h>
#include <argand/window_transition.h>
#include <stdio.h>
#define LIST(family, kind, type) for (size_t i = 0; i < argand_##kind##_count(); ++i) { type info; \\
    if (argand_##kind##_info(i, &info) == ARGAND_RESULT_OK) printf("%s\\t%s\\n", family, info.name); }
int main(void)
{
    LIST("Text transitions", text_transition, ArgandTextTransitionInfo)
    LIST("Window transitions", window_transition, ArgandWindowTransitionInfo)
    LIST("Window backgrounds", window_background, ArgandNameInfo)
    LIST("Weather", weather, ArgandWeatherInfo)
    LIST("Surface fields", surface_field, ArgandNameInfo)
    LIST("Skies", sky, ArgandNameInfo)
    LIST("Stage backgrounds", stage_background, ArgandNameInfo)
    LIST("Stage inks", stage_ink, ArgandNameInfo)
    LIST("Prompt looks", prompt_material, ArgandNameInfo)
    LIST("Pattern materials", material_stock, ArgandStockMaterialInfo)
    LIST("Widget looks", widget_look, ArgandNameInfo)
    return 0;
}
`;

test('every stock effect of the SDK is on the Workshop shelf, as the SDK enumerates it, and plays', {skip}, async () => {
    const dir = join(scratch, 'enumerate');
    mkdirSync(dir, {recursive: true});
    writeFileSync(join(dir, 'main.c'), ENUMERATE);
    writeFileSync(join(dir, 'CMakeLists.txt'), 'cmake_minimum_required(VERSION 3.20)\nproject(enumerate C)\n' +
        'find_package(Argand 0.2 CONFIG REQUIRED COMPONENTS spatial)\nadd_executable(enumerate main.c)\n' +
        'target_link_libraries(enumerate PRIVATE Argand::argand Argand::spatial)\n');
    execFileSync('cmake', ['-S', dir, '-B', join(dir, 'build'), `-DCMAKE_PREFIX_PATH=${install}`], {stdio: 'pipe'});
    execFileSync('cmake', ['--build', join(dir, 'build')], {stdio: 'pipe'});
    const sdk = new Map();
    for (const line of execFileSync(join(dir, 'build', 'enumerate'), {encoding: 'utf8'}).trim().split('\n')) {
        const [family, name] = line.split('\t');
        if (!sdk.has(family)) sdk.set(family, []);
        sdk.get(family).push(name);
    }
    const browser = await launch({width: 1600, height: 1000});
    try {
        const page = await workshopPage(browser);
        const shelf = await page.evaluate('workshop.effects()');
        for (const [family, names] of sdk) {
            const on = shelf.filter(e => e.family === family).map(e => e.name);
            assert.deepEqual([...on].sort(), [...names].sort(), `${family}: the shelf holds what the SDK enumerates`);
        }
        assert.equal(shelf.length, [...sdk.values()].reduce((n, names) => n + names.length, 0), 'no effect on the shelf the SDK does not have');
        // Each plays: the scene takes it, it draws, and over a second most move.
        const results = [];
        for (const e of shelf) results.push({...e, ...await page.evaluate(`workshop.tryEffect(${JSON.stringify(e.family)}, ${JSON.stringify(e.name)})`)});
        const refused = results.filter(r => !r.ok).map(r => `${r.family}/${r.name}: ${r.error}`);
        assert.deepEqual(refused, [], 'every effect is taken by the scene');
        const blank = results.filter(r => !r.drawn).map(r => `${r.family}/${r.name}`);
        assert.deepEqual(blank, [], 'every effect draws');
        const still = results.filter(r => !r.moved).map(r => `${r.family}/${r.name}`);
        console.log(`${shelf.length} effects in ${sdk.size} families: ${results.length - still.length} move between 0.4 and 1.4 s` +
                    (still.length ? `; still there: ${still.join(', ')}` : ''));
        // From the shelf itself: one of each family, clicked.
        await page.evaluate(`workshop.newProject && workshop.newProject()`);
        await page.waitFor('workshop.project().elements.length === 0');
        for (const family of sdk.keys()) {
            const before = await page.evaluate('workshop.project().elements.length');
            await page.evaluate(`(() => { const b = document.querySelector('button[data-family=${JSON.stringify(family)}]');
                b.closest('details').open = true; b.click(); return true; })()`);
            await page.waitFor(`workshop.project().elements.length > ${before}`, 60000);
        }
    } finally {
        await browser.close();
    }
});

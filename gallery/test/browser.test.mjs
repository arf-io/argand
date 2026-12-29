// The built pages in headless Chrome (driven over the DevTools protocol):
// every Gallery entry opened, seeked to each sample time and its cells, as
// the page reports them, compared with the native runner; a Workshop
// edit, drag, undo, redo, export and re-import made with real input events,
// and the C program exported from the browser built and compared with the
// page's cells. Screenshots go to dist/pictures/ when ARGAND_SCREENSHOTS
// is set (ARGAND_SCREENSHOTS=1 node --test gallery/test/browser.test.mjs).
//
// CHROME names the browser; without one the test is skipped and says so.
import {test} from 'node:test';
import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {pathToFileURL} from 'node:url';
import {chromePath, launch} from '../../tools/gallery/chrome.mjs';
import {differing, nativeDump} from './compare.mjs';
import {paths} from './paths.mjs';

const {repo, runners, install, dist} = paths();
const shots = process.env.ARGAND_SCREENSHOTS ? join(repo, 'dist', 'pictures') : null;
if (shots) mkdirSync(shots, {recursive: true});
const catalogue = JSON.parse(readFileSync(join(repo, 'gallery', 'catalogue.json'), 'utf8'));
const scratch = mkdtempSync(join(tmpdir(), 'argand-browser-'));
process.on('exit', () => rmSync(scratch, {recursive: true, force: true}));
let chrome = null;
try { chrome = chromePath(); } catch { chrome = null; }
const SHOWCASE = ['scene-model-view-knot', 'scene-graph-3d', 'scene-surface-float', 'scene-status-modes'];

test('the Gallery renders every entry as the native runner does', {skip: !chrome && 'no Chrome on this machine'}, async () => {
    const browser = await launch({width: 1600, height: 1000});
    try {
        const page = await browser.page();
        await page.goto(pathToFileURL(join(dist, 'Argand-Gallery.html')).href);
        const ids = await page.evaluate('argand.entries.map(e => e.id)');
        assert.equal(ids.length, catalogue.entries.length);
        let renders = 0, cells = 0;
        for (const entry of catalogue.entries) {
            await page.evaluate(`argand.open(${JSON.stringify(entry.id)}).then(() => argand.pause())`);
            // Entries without a check (catalog command sequences the catalog
            // vocabulary does not draw whole yet) open and play; the page
            // shows which step was rejected and must raise no exception.
            for (const t of entry.check?.samplesMs ?? []) {
                const tsv = await page.evaluate(`argand.seek(${t}).then(() => argand.cells())`);
                assert.deepEqual(await page.evaluate('argand.failures()'), [], `${entry.id}: steps failed in the page`);
                const d = differing(nativeDump(runners, repo, entry, t, scratch), tsv);
                assert.equal(d.differing.length, 0, `${entry.id} at ${t} ms: ${d.differing.length} of ${d.cells} cells differ`);
                renders++; cells += d.cells;
            }
            if (shots && SHOWCASE.includes(entry.id)) {
                const clip = await page.evaluate(`(() => { const r = document.querySelector('.stage-frame').getBoundingClientRect();
                    return {x: r.x, y: r.y, width: r.width, height: Math.min(r.height, innerHeight - r.y)}; })()`);
                await page.screenshot(join(shots, `entry-${entry.id.replace(/^scene-/, '')}.png`), clip);
            }
        }
        console.log(`# Chrome: ${catalogue.entries.length} entries, ${renders} renders, ${cells} cells equal to the native runner`);
        const requests = page.logs.filter(l => l.startsWith('request:'));
        assert.equal(requests.length, 1, `the page made no requests beyond loading itself: ${requests.join(', ')}`);
        assert.deepEqual(page.logs.filter(l => l.startsWith('exception')), []);
        if (shots) {
            await page.evaluate(`argand.open('scene-graph-3d').then(() => { argand.pause(); return argand.seek(1200); })`);
            await page.screenshot(join(shots, 'gallery.png'));
        }
    } finally { await browser.close(); }
});

test('the Workshop edits, undoes, redoes, exports and re-imports a project', {skip: !chrome && 'no Chrome on this machine'}, async () => {
    const browser = await launch({width: 1600, height: 1000});
    try {
        const page = await browser.page();
        await page.goto(pathToFileURL(join(dist, 'Argand-Workshop.html')).href);
        const settle = () => page.evaluate('workshop.settled()');
        const project = () => page.evaluate('workshop.project()');
        const start = await project();

        // place a component with a real click on its palette button
        const before = start.elements.length;
        await page.evaluate(`[...document.querySelectorAll('.palette-list button')].find(b => b.textContent === 'progress').click()`);
        await page.waitFor(`workshop.project().elements.length === ${before + 1}`);
        await settle();
        const placed = (await project()).elements.at(-1);
        assert.equal(placed.op, 'progress');

        // drag it two columns right and three rows down with pointer events
        const r = await page.evaluate('workshop.cellRect()');
        const at = (x, y) => [r.left + (x + 0.5) * r.cw, r.top + (y + 0.5) * r.ch];
        const [x0, y0] = at(placed.x + 1, placed.y);
        const [x1, y1] = at(placed.x + 3, placed.y + 3);
        const historyBefore = await page.evaluate('workshop.history().length');
        await page.mouse('mousePressed', x0, y0, {buttons: 1});
        for (let k = 1; k <= 6; k++) await page.mouse('mouseMoved', x0 + (x1 - x0) * k / 6, y0 + (y1 - y0) * k / 6, {buttons: 1});
        await page.mouse('mouseReleased', x1, y1, {buttons: 0});
        await page.waitFor(`workshop.history().length === ${historyBefore + 1}`);
        let moved = (await project()).elements.find(e => e.id === placed.id);
        assert.deepEqual([moved.x, moved.y], [placed.x + 2, placed.y + 3], 'the drag moved the element');
        const draggedCells = await page.evaluate('workshop.cells()');
        if (shots) await page.screenshot(join(shots, 'workshop.png'));

        // undo and redo from the keyboard (the stage has focus after the click)
        const ctrl = process.platform === 'darwin' ? 4 : 2;
        const key = async (shift = false) => {
            const mods = ctrl | (shift ? 8 : 0);
            await page.key('keyDown', {key: 'z', code: 'KeyZ', windowsVirtualKeyCode: 90, modifiers: mods});
            await page.key('keyUp', {key: 'z', code: 'KeyZ', windowsVirtualKeyCode: 90, modifiers: mods});
            await settle();
        };
        await key();
        moved = (await project()).elements.find(e => e.id === placed.id);
        assert.deepEqual([moved.x, moved.y], [placed.x, placed.y], 'undo restored the position');
        await key(true);
        moved = (await project()).elements.find(e => e.id === placed.id);
        assert.deepEqual([moved.x, moved.y], [placed.x + 2, placed.y + 3], 'redo moved it again');
        assert.equal(await page.evaluate('workshop.cells()'), draggedCells, 'redo renders the same cells');

        // edit a field through the generated inspector: the label of the first button
        const button = (await project()).elements.find(e => e.op === 'button');
        if (button) {
            await page.evaluate(`workshop.select(${JSON.stringify(button.id)})`);
            await page.evaluate(`(() => { const i = [...document.querySelectorAll('.field')].find(f => f.querySelector('label')?.textContent === 'label')
                .querySelector('input'); i.value = 'Abort'; i.dispatchEvent(new Event('change')); })()`);
            await page.waitFor(`workshop.project().elements.find(e => e.id === ${JSON.stringify(button.id)}).fields.label === 'Abort'`);
            await settle();
            assert.match(await page.evaluate('workshop.cells()'), /\t65\t/, 'the edited label is drawn (A)');
        }

        // Edit mode keeps typing out of the scene: with a prompt placed and
        // another element selected, "]" raises the selection and the prompt's
        // text does not change.
        const promptId = await page.evaluate(`workshop.place('prompt')`);
        assert.ok(promptId, 'a prompt was placed');
        await settle();
        const promptText = () => page.evaluate(`JSON.stringify(JSON.parse(workshop.workshop.scene.snapshot()).live.saved?.[${JSON.stringify(promptId)}] ?? null)`);
        const textBefore = await promptText();
        await page.evaluate(`workshop.select(${JSON.stringify(placed.id)})`);
        await page.evaluate(`document.querySelector('.stage-input').focus()`);
        const order = async () => (await project()).elements.map(e => e.id);
        const orderBefore = await order();
        await page.key('keyDown', {key: ']', code: 'BracketRight', text: ']', windowsVirtualKeyCode: 221});
        await page.key('keyUp', {key: ']', code: 'BracketRight', windowsVirtualKeyCode: 221});
        await page.insertText('x');
        await settle();
        const orderAfter = await order();
        assert.notDeepEqual(orderAfter, orderBefore, '"]" reordered the layers');
        assert.equal(orderAfter.indexOf(placed.id), orderBefore.indexOf(placed.id) + 1, 'the selection moved up one');
        assert.equal(await promptText(), textBefore, 'no keystroke reached the prompt in Edit mode');
        await page.evaluate(`workshop.workshop.remove(${JSON.stringify(promptId)})`);
        await settle();

        // export, start a new project, re-import through the file input
        const exported = await page.evaluate('workshop.exportText()');
        const cellsBefore = await page.evaluate('workshop.cells()');
        const file = join(scratch, 'exported.argand.json');
        writeFileSync(file, exported);
        await page.evaluate(`[...document.querySelectorAll('#workshop-project button')].find(b => b.textContent === 'New').click()`);
        await page.waitFor('workshop.project().elements.length === 0');
        await settle();
        const {root} = await page.call('DOM.getDocument', {depth: -1});
        const {nodeId} = await page.call('DOM.querySelector', {nodeId: root.nodeId, selector: '#import-file'});
        await page.call('DOM.setFileInputFiles', {nodeId, files: [file]});
        await page.waitFor(`workshop.project().elements.length === ${JSON.parse(exported).elements.length}`);
        await settle();
        assert.deepEqual(await project(), JSON.parse(exported), 'the re-imported project equals the export');
        assert.equal(await page.evaluate('workshop.cells()'), cellsBefore, 'and renders the same cells');

        // the C program exported from the page renders the page's cells
        const files = await page.evaluate(`workshop.workshop.files('c')`);
        const dir = join(scratch, 'c');
        mkdirSync(dir, {recursive: true});
        for (const [name, text] of Object.entries(files)) writeFileSync(join(dir, name), text);
        assert.doesNotMatch(files['main.c'], /does not register/, 'the project needs only the installed SDK');
        execFileSync('cmake', ['-S', dir, '-B', join(dir, 'build'), `-DCMAKE_PREFIX_PATH=${install}`], {stdio: 'pipe'});
        execFileSync('cmake', ['--build', join(dir, 'build')], {stdio: 'pipe'});
        const binary = join(dir, 'build', files['CMakeLists.txt'].match(/add_executable\((\w+)/)[1]);
        execFileSync(binary, ['--dump', join(dir, 'cells.tsv')], {stdio: 'pipe'});  // throws on a non-zero exit
        const d = differing(readFileSync(join(dir, 'cells.tsv'), 'utf8'), await page.evaluate('workshop.cells()'));
        assert.equal(d.differing.length, 0, `exported C: ${d.differing.length} of ${d.cells} cells differ`);
        console.log(`# Workshop: placed, dragged, undone, redone, edited, reordered from the keyboard, exported, re-imported; the page's own export, built as C, exits 0 and equals the page on ${d.cells} cells`);
        assert.deepEqual(page.logs.filter(l => l.startsWith('exception')), []);
    } finally { await browser.close(); }
});

test('the Gallery plays on its clock and takes text and IME input', {skip: !chrome && 'no Chrome on this machine'}, async () => {
    const browser = await launch({width: 1600, height: 1000});
    try {
        const page = await browser.page();
        await page.goto(pathToFileURL(join(dist, 'Argand-Gallery.html')).href + '#scene-prompt-typing');
        // the page measures its own wall time, from the seek to 0 until the sample
        await page.evaluate(`argand.open('scene-prompt-typing').then(() => { argand.pause(); return argand.seek(0); })
                             .then(() => { window.playedAt = performance.now(); argand.gallery.play(); })`);
        // The script ends at 0.9 s of the scene. A busy machine takes longer for that than the clock on the wall: the page leaves
        // out what it falls behind.
        await page.waitFor('argand.gallery.scene.time > 1200000', 60000).catch(() => {});
        const live = await page.evaluate(`({time: argand.gallery.scene.time, next: argand.gallery.playback.next,
                                            steps: argand.gallery.playback.steps.length, wall: performance.now() - window.playedAt})`);
        const elapsed = live.wall * 1000;
        await page.evaluate('argand.pause()');
        assert.equal(live.next, live.steps, 'the scripted input ran on the live clock');
        assert.ok(live.time > 1200000 && live.time <= elapsed + 50000, `scene time ${live.time} us tracks wall time ${elapsed} us`);
        // focus the stage with a click, then type and compose through the hidden textarea
        const r = await page.evaluate(`(() => { const c = document.querySelector('canvas.cells').getBoundingClientRect();
                                               return {x: c.x + c.width / 2, y: c.y + c.height - 20}; })()`);
        await page.mouse('mousePressed', r.x, r.y);
        await page.mouse('mouseReleased', r.x, r.y);
        assert.equal(await page.evaluate('document.activeElement.className'), 'stage-input');
        const before = await page.evaluate('JSON.parse(argand.gallery.scene.snapshot()).live.saved.prompt.text');
        await page.insertText(' typed');
        await page.call('Input.imeSetComposition', {text: 'かな', selectionStart: 2, selectionEnd: 2});
        await page.insertText('かな');
        const after = await page.evaluate('JSON.parse(argand.gallery.scene.snapshot()).live.saved.prompt.text');
        assert.equal(after, before + ' typedかな', 'text and the composed text reached the prompt once');
        assert.match(await page.evaluate(`document.querySelector('.mirror').textContent`), /typedかな/, 'the text mirror shows it');
        console.log(`# live: ${live.steps} steps on the clock, ${(live.time / 1e6).toFixed(3)} s scene in ${(elapsed / 1e6).toFixed(3)} s wall; prompt now ${JSON.stringify(after)}`);
    } finally { await browser.close(); }
});

test('Gallery controls: a generated field, the scrub bar and paste', {skip: !chrome && 'no Chrome on this machine'}, async () => {
    const browser = await launch({width: 1600, height: 1000});
    try {
        const page = await browser.page();
        await page.goto(pathToFileURL(join(dist, 'Argand-Gallery.html')).href);
        // scrub with the range input to a sample time; the page equals the native runner there
        const entry = catalogue.entries.find(e => e.id === 'scene-weather-rain-threads');
        await page.evaluate(`argand.open('${entry.id}').then(() => argand.pause())`);
        const t = entry.check.samplesMs[1];
        await page.evaluate(`(() => { const s = document.querySelector('.scrub'); s.value = ${t};
                                      s.dispatchEvent(new Event('input')); s.dispatchEvent(new Event('change')); })()`);
        await page.waitFor(`argand.gallery.scene && argand.gallery.scene.time === ${t * 1000}`);
        await page.evaluate('argand.gallery.queue');
        const d = differing(nativeDump(runners, repo, entry, t, scratch), await page.evaluate('argand.cells()'));
        assert.equal(d.differing.length, 0, `scrubbed to ${t} ms: ${d.differing.length} cells differ`);

        // a generated value control: /value of the progress widget
        await page.evaluate(`argand.open('widget-progress-default').then(() => argand.pause())`);
        const before = await page.evaluate('argand.cells()');
        await page.evaluate(`(() => { const f = [...document.querySelectorAll('.values .field')].find(f => f.querySelector('label').textContent === '/value');
                                      const i = f.querySelector('input[type=number]'); i.value = '0.9'; i.dispatchEvent(new Event('change')); })()`);
        await page.waitFor(`argand.gallery.doc.steps.find(s => s.op === 'define' && s.path === '/value').value === 0.9`);
        await page.evaluate('argand.gallery.queue');
        const after = await page.evaluate('argand.cells()');
        assert.notEqual(after, before, 'the edited value changed the render');
        assert.equal(await page.evaluate(`argand.gallery.scene.info().values['/value']`), 0.9);
        assert.match(await page.evaluate(`document.querySelector('[aria-label="Document JSON"]').textContent`), /"value": 0\.9/,
                     'the shown document carries the edit');

        // paste into the prompt through the stage's textarea
        await page.evaluate(`argand.open('scene-prompt-typing').then(() => argand.pause())`);
        const text = () => page.evaluate('JSON.parse(argand.gallery.scene.snapshot()).live.saved.prompt.text');
        const was = await text();
        await page.evaluate(`(() => { const dt = new DataTransfer(); dt.setData('text/plain', ' pasted');
            const input = document.querySelector('.stage-input'); input.focus();
            input.dispatchEvent(new ClipboardEvent('paste', {clipboardData: dt, bubbles: true, cancelable: true})); })()`);
        assert.equal(await text(), was + ' pasted', 'the paste reached the prompt');
        // Copy and cut are the browser's events too, answered with what is selected and left alone when nothing is. The
        // page's own ways to the clipboard are replaced: a browser without a window writes the computer's.
        const copy = kind => page.evaluate(`(() => { navigator.clipboard.writeText = navigator.clipboard.write = async () => {}; document.execCommand = () => false;
            const e = new ClipboardEvent('${kind}', {clipboardData: new DataTransfer(), bubbles: true, cancelable: true});
            document.querySelector('.stage-input').dispatchEvent(e); return [e.defaultPrevented, e.clipboardData.getData('text/plain')]; })()`);
        assert.deepEqual(await copy('copy'), [false, ''], 'nothing is selected');
        await page.key('rawKeyDown', {key: 'a', code: 'KeyA', windowsVirtualKeyCode: 65, modifiers: 2});
        await page.key('keyUp', {key: 'a', code: 'KeyA', windowsVirtualKeyCode: 65, modifiers: 2});
        assert.deepEqual(await copy('copy'), [true, was + ' pasted'], 'the whole line is copied');
        assert.equal(await text(), was + ' pasted', 'and stays');
        assert.deepEqual(await copy('cut'), [true, was + ' pasted'], 'the whole line is cut');
        assert.equal(await text(), '', 'and is gone');
        console.log(`# Gallery: scrubbed to ${t} ms equal to the native runner; /value edited through its generated control; pasted, copied and cut`);
    } finally { await browser.close(); }
});

test('typing and Backspace edit a prompt and an editor, and the text mirror follows', {skip: !chrome && 'no Chrome on this machine'}, async () => {
    const browser = await launch({width: 1600, height: 1000});
    const backspace = {key: 'Backspace', code: 'Backspace', windowsVirtualKeyCode: 8, nativeVirtualKeyCode: 8};
    const out = [];
    // Type "xyz" and press Backspace; text() reads the element's live text.
    const edit = async (page, what, text, mirror) => {
        const before = await text();
        await page.insertText('xyz');
        const typed = await text();
        assert.equal(typed.length, before.length + 3, `${what}: typing reached it (${JSON.stringify(before)} -> ${JSON.stringify(typed)})`);
        assert.ok(typed.includes('xyz'), `${what}: the typed text is in it`);
        await page.key('keyDown', backspace);
        await page.key('keyUp', backspace);
        const after = await text();
        assert.equal(after.length, typed.length - 1, `${what}: Backspace removed one character (${JSON.stringify(after)})`);
        assert.ok(after.includes('xy') && !after.includes('xyz'), `${what}: the character before the caret went`);
        const shown = await mirror();
        assert.ok(shown.includes(after) && !shown.includes(typed), `${what}: the text mirror shows ${JSON.stringify(after)}, not the text before`);
        out.push(`${what} ${JSON.stringify(typed)} -> ${JSON.stringify(after)}`);
    };
    try {
        // A prompt: the Gallery's prompt entry focuses its prompt; the stage takes the keys.
        const gallery = await browser.page();
        await gallery.goto(pathToFileURL(join(dist, 'Argand-Gallery.html')).href + '#scene-prompt-typing');
        await gallery.evaluate(`argand.open('scene-prompt-typing').then(() => argand.pause())`);
        const c = await gallery.evaluate(`(() => { const r = document.querySelector('canvas.cells').getBoundingClientRect(); return {x: r.x + r.width / 2, y: r.y + r.height - 20}; })()`);
        await gallery.mouse('mousePressed', c.x, c.y);
        await gallery.mouse('mouseReleased', c.x, c.y);
        await edit(gallery, 'prompt', () => gallery.evaluate('JSON.parse(argand.gallery.scene.snapshot()).live.saved.prompt.text'),
                   () => gallery.evaluate(`document.querySelector('.mirror').textContent`));
        assert.deepEqual(gallery.logs.filter(l => l.startsWith('exception')), []);

        // An editor placed in the Workshop: Interact mode hands keys and the
        // pointer to the scene (Edit mode takes Backspace as "delete").
        const page = await browser.page();
        await page.goto(pathToFileURL(join(dist, 'Argand-Workshop.html')).href);
        const id = await page.evaluate(`workshop.place('editor')`);
        assert.ok(id, 'an editor was placed');
        await page.evaluate('workshop.settled()');
        // authored text through the inspector; typing then replaces it in the mirror
        await page.evaluate(`(() => { const f = [...document.querySelectorAll('#workshop-element .field')].filter(f => !f.closest('details'))
            .find(f => f.querySelector('label')?.textContent === 'text'); const i = f.querySelector('input,textarea');
            i.value = 'draft'; i.dispatchEvent(new Event('change')); })()`);
        await page.waitFor(`workshop.project().elements.find(e => e.id === ${JSON.stringify(id)}).fields.text === 'draft'`);
        await page.evaluate('workshop.settled()');
        await page.evaluate(`workshop.workshop.setMode('interact')`);
        const r = await page.evaluate('workshop.cellRect()');
        const e = (await page.evaluate('workshop.project()')).elements.find(x => x.id === id);
        const [x, y] = [r.left + (e.x + 1.5) * r.cw, r.top + (e.y + 0.5) * r.ch];
        await page.mouse('mousePressed', x, y, {buttons: 1});
        await page.mouse('mouseReleased', x, y, {buttons: 0});
        const mirrored = () => page.evaluate(`[...document.querySelectorAll('.mirror li')].find(li => li.querySelector('code')?.textContent === ${JSON.stringify(id)})
            ?.querySelector('.mirror-text')?.textContent ?? ''`);
        assert.equal(await mirrored(), ' "draft"', 'the mirror shows the authored text before input');
        await edit(page, 'editor', () => page.evaluate(`JSON.parse(workshop.workshop.scene.snapshot()).live.saved?.[${JSON.stringify(id)}]?.text ?? 'draft'`),
                   () => page.evaluate(`document.querySelector('.mirror').textContent`));
        const live = await page.evaluate(`JSON.parse(workshop.workshop.scene.snapshot()).live.saved[${JSON.stringify(id)}].text`);
        assert.equal(await mirrored(), ` "${live}"`, 'the mirror shows the edited text in place of the authored one');
        assert.deepEqual(page.logs.filter(l => l.startsWith('exception')), []);
        console.log(`# keyboard editing through the stock key map: ${out.join('; ')}; the text mirror shows the edited text`);
    } finally { await browser.close(); }
});

// The size of the letters in the Gallery and Argand Stage, in headless Chrome against the built site: that the whole program
// is in the window of a telephone when nobody has chosen, that each choice is drawn in its size while the program runs on, that
// the browser keeps it, also for the other program, and that two fingers move what is larger than the window.
//   node site/test/letters.mjs DIST_DIR [--pictures DIR]
// It serves DIST_DIR itself on a free local port. Exits 1 with the reasons when a check fails.
import {readFileSync, statSync} from 'node:fs';
import {createServer} from 'node:http';
import {extname, join, normalize} from 'node:path';
import {launch} from '../../tools/gallery/chrome.mjs';
import {SIZES} from '../src/js/letters.mjs';

const dist = process.argv[2] ?? 'dist-site', pictures = process.argv.indexOf('--pictures') < 0 ? null : process.argv[process.argv.indexOf('--pictures') + 1];
const types = {'.html': 'text/html', '.js': 'text/javascript', '.mjs': 'text/javascript', '.css': 'text/css', '.wasm': 'application/wasm', '.json': 'application/json'};
const server = createServer((request, response) => {
    let file = join(dist, normalize(decodeURIComponent(new URL(request.url, 'http://local').pathname)).replace(/^(\.\.[\/\\])+/, ''));
    try {
        if (statSync(file).isDirectory()) file = join(file, 'index.html');
        response.writeHead(200, {'content-type': types[extname(file)] ?? 'application/octet-stream'});
        response.end(readFileSync(file));
    } catch { response.writeHead(404); response.end(); }
});
await new Promise(resolve => server.listen(0, '127.0.0.1', resolve));
const base = `http://127.0.0.1:${server.address().port}/`;
let failed = 0;
const expect = (right, message) => { console.log(`${right ? 'ok  ' : 'FAIL'} ${message}`); if (!right) failed++; };
const later = ms => new Promise(done => setTimeout(done, ms));

const BOX = `document.querySelector('.stage')`, STAGE = `${BOX}?.stage`;
const state = `(() => { const box = ${BOX}, s = box.stage, g = s.grid(), select = document.getElementById('letters'), hint = document.getElementById('letters-hint'), c = s.canvas.getBoundingClientRect();
    return {chosen: select.value, cell: g.cell, columns: g.columns, rows: g.rows, box: [box.clientWidth, box.clientHeight], all: [box.scrollWidth, box.scrollHeight], at: [box.scrollLeft, box.scrollTop],
            canvas: [c.width, c.height], hint: hint.hidden ? '' : hint.textContent, select: select.getBoundingClientRect().height, same: window.program === undefined || window.program === s.app, page: document.documentElement.scrollWidth}; })()`;
const choose = id => `(() => { const s = document.getElementById('letters'); s.value = ${JSON.stringify(id)}; s.dispatchEvent(new Event('change', {bubbles: true})); })()`;

async function open(page, path) {
    await page.call('Page.navigate', {url: base + path});
    await page.waitFor(`${STAGE}?.canvas.width > 300 && ${STAGE}.last > 0 && !${BOX}.classList.contains('preparing')`, 90000);
    await later(700);
    await page.evaluate(`void (window.program = ${STAGE}.app)`);
}

async function phone(path, other) {
    const width = 390, height = 844, ratio = 3, browser = await launch({width: 600, height, scale: ratio});
    try {
        const page = await browser.page('about:blank', {width, height});
        await page.call('Emulation.setDeviceMetricsOverride', {width, height, deviceScaleFactor: 0, mobile: true});
        await page.call('Emulation.setTouchEmulationEnabled', {enabled: true, maxTouchPoints: 2});
        await open(page, path);
        const first = await page.evaluate(state);
        expect(first.chosen === 'fitted' && first.columns >= 72 && first.all[0] <= first.box[0] && first.all[1] <= first.box[1], `${path} nobody has chosen: all ${first.columns} by ${first.rows} cells are in the window`);
        expect(first.select >= 44, `${path} the control is ${first.select} px high`);
        if (pictures) await page.screenshot(join(pictures, `letters-${path.slice(0, -1)}-fitted.png`));
        // Every choice, one after the other, in the program that runs; and back to the first.
        for (const {id, cell} of [...SIZES.slice(1), SIZES[0]]) {
            await page.evaluate(choose(id));
            const now = await page.waitFor(`(() => { const s = ${state}; return s.chosen === '${id}' && s.hint && Math.abs(s.cell - ${cell || first.cell}) <= 0.5 / ${ratio} + 0.001 && Math.abs(s.canvas[0] - s.columns * s.cell) < 1.5 && s; })()`, 8000).catch(() => null);
            expect(now, `${path} ${id}: drawn in letters of ${cell || first.cell} px`);
            if (!now) { console.log(JSON.stringify(await page.evaluate(state))); continue; }
            const larger = now.all[0] > now.box[0] || now.all[1] > now.box[1];
            expect(now.same && now.page <= width, `${path} ${id}: the same program runs on, ${now.columns} by ${now.rows} cells, and the page is no wider than the window`);
            expect(larger === (72 * now.cell > now.box[0] || now.rows * now.cell * 2 > now.box[1]) && now.hint.startsWith(larger ? 'Two fingers' : 'The whole program'), `${path} ${id}: it says "${now.hint}"`);
            if (pictures) await page.screenshot(join(pictures, `letters-${path.slice(0, -1)}-${id}.png`));
        }
        await page.evaluate(choose('large'));
        await page.waitFor(`${BOX}.scrollWidth > ${BOX}.clientWidth`, 8000);
        await later(300);
        // One finger is the program's, two move the window over it.
        await page.evaluate(`(() => { ${BOX}.scrollTo(100, 0); window.heard = []; const app = ${STAGE}.app, was = app.pointer; app.pointer = function (...a) { window.heard.push(a[0]); return was.apply(this, a); }; })()`);
        const touch = (type, ...at) => page.call('Input.dispatchTouchEvent', {type, touchPoints: at.map(([x, y], id) => ({x, y, id}))});
        // A slow browser hands the page a finger's moves with its next picture, which may take half a second: they are waited for,
        // and a moment more, in which nothing may come that does not belong there.
        const come = async what => { await page.waitFor(what, 8000).catch(() => {}); await later(200); };
        await touch('touchStart', [200, 400]); await touch('touchMove', [170, 400]); await touch('touchMove', [140, 400]); await touch('touchEnd');
        await come('window.heard.length > 0');
        const one = await page.evaluate(`({at: ${BOX}.scrollLeft, heard: window.heard.length})`);
        expect(one.at === 100 && one.heard > 0, `${path} one finger is the program's: the window stays at ${one.at}, the program heard ${one.heard} times of it`);
        await page.evaluate('void (window.heard.length = 0)');
        await touch('touchStart', [200, 400]); await touch('touchStart', [200, 400], [260, 400]);
        await page.evaluate('void (window.heard.length = 0)');
        for (const x of [20, 40, 60, 80]) await touch('touchMove', [200 - x, 400], [260 - x, 400]);
        await come(`${BOX}.scrollLeft >= 178`);
        const two = await page.evaluate(`({at: ${BOX}.scrollLeft, heard: window.heard.length})`);
        await touch('touchEnd');
        expect(Math.abs(two.at - 180) <= 2 && !two.heard, `${path} two fingers move it by as much as they moved, 80 px (it is at ${two.at}, from 100), and the program hears ${two.heard} times of them`);
        // The browser keeps it: for the next visit, and for the other program.
        await open(page, path);
        expect((await page.evaluate(state)).chosen === 'large', `${path} opened again: still large`);
        await open(page, other);
        const there = await page.evaluate(state);
        expect(there.chosen === 'large' && Math.abs(there.cell - 12) < 0.2, `${path} chosen here, ${other} has it too`);
        // Keys on the control are the control's.
        await page.evaluate(`(() => { window.keys = 0; const app = ${STAGE}.app, was = app.key; app.key = function (...a) { window.keys++; return was.apply(this, a); }; document.getElementById('letters').focus(); })()`);
        await page.key('keyDown', {key: 'm', code: 'KeyM', text: 'm', windowsVirtualKeyCode: 77}); await page.key('keyUp', {key: 'm', code: 'KeyM', windowsVirtualKeyCode: 77});
        await later(300);
        expect(await page.evaluate('window.keys') === 0, `${other} a key on the control does not reach the program`);
        // A word that was kept and is none of them is no choice.
        await page.evaluate(`localStorage.setItem('argand-letters', 'enormous')`);
        await open(page, path);
        expect((await page.evaluate(state)).chosen === 'fitted', `${path} a kept word that is no size: fitted`);
        // Without storage a choice holds for the visit.
        await page.call('Page.addScriptToEvaluateOnNewDocument', {source: `Object.defineProperty(window, 'localStorage', {get() { throw new DOMException('off', 'SecurityError'); }});`});
        await open(page, path);
        await page.evaluate(choose('medium'));
        expect(await page.waitFor(`Math.abs(${STAGE}.grid().cell - 9) < 0.2`, 8000).then(() => true, () => false), `${path} without storage: medium, for this visit`);
    } finally { await browser.close(); }
}

async function desk(path) {
    const browser = await launch({width: 1440, height: 900, scale: 1});
    try {
        const page = await browser.page('about:blank', {width: 1440, height: 900});
        await open(page, path);
        const is = await page.evaluate(state);
        expect(is.chosen === 'fitted' && is.cell === 9 && is.all[0] <= is.box[0] && is.all[1] <= is.box[1], `${path} on a desk: fitted is 9 px, ${is.columns} by ${is.rows} cells`);
        if (pictures) await page.screenshot(join(pictures, `letters-${path.slice(0, -1)}-desk.png`));
    } finally { await browser.close(); }
}

await phone('gallery/', 'stage/');
await phone('stage/', 'gallery/');
for (const path of ['gallery/', 'stage/']) await desk(path);
server.close();
console.log(failed ? `${failed} failed` : 'all passed');
process.exit(failed ? 1 : 0);

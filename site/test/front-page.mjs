// The front page as a visitor uses it, in headless Chrome against the built site: it is scrolled from one part to the
// next, the program that hangs there runs beside the page and is played where it hangs, Argand Stage shows itself and
// opens, the characters all is drawn with are chosen, and a lost graphics context comes back.
//   node site/test/front-page.mjs DIST_DIR [--only visit|stage|itself|rest] [--pictures DIR]
// Each of these has pages of its own and can run beside the others; without --only all of them run. It serves DIST_DIR
// itself on a free local port. Exits 1 with the reasons when a check fails.
import {readFileSync, statSync} from 'node:fs';
import {createServer} from 'node:http';
import {extname, join, normalize} from 'node:path';
import {launch, patience} from '../../tools/gallery/chrome.mjs';

const dist = process.argv[2] ?? 'dist-site', pictures = process.argv.indexOf('--pictures') < 0 ? null : process.argv[process.argv.indexOf('--pictures') + 1];
const PARTS = {visit, stage, itself, rest}, only = process.argv.includes('--only') ? process.argv[process.argv.indexOf('--only') + 1] : null;
if (only !== null && !Object.hasOwn(PARTS, only)) { console.error(`--only is one of ${Object.keys(PARTS).join(', ')}`); process.exit(2); }
const types = {'.html': 'text/html', '.js': 'text/javascript', '.mjs': 'text/javascript', '.css': 'text/css', '.wasm': 'application/wasm',
               '.json': 'application/json', '.png': 'image/png', '.svg': 'image/svg+xml', '.woff2': 'font/woff2'};
const server = createServer((request, response) => {
    const path = decodeURIComponent(new URL(request.url, 'http://local').pathname);
    let file = join(dist, normalize(path).replace(/^(\.\.[\/\\])+/, ''));
    try {
        if (statSync(file).isDirectory()) file = join(file, 'index.html');
        response.writeHead(200, {'content-type': types[extname(file)] ?? 'application/octet-stream'});
        response.end(readFileSync(file));
    } catch { response.writeHead(404); response.end(); }
});
await new Promise(resolve => server.listen(0, '127.0.0.1', resolve));
const base = `http://127.0.0.1:${server.address().port}/`;
const wait = ms => new Promise(r => setTimeout(r, ms * patience()));
const failures = [];
const expect = (condition, message) => { console.log(`${condition ? 'ok  ' : 'FAIL'} ${message}`); if (!condition) failures.push(message); };
const browser = await launch({width: 1280, height: 1100, scale: 1});

const STAGE = `document.querySelector('.story .stage')?.stage`;
const {storyOf} = await import('../pages.mjs');
const story = storyOf(readFileSync(new URL('../../apps/front/story.h', import.meta.url), 'utf8'));
// The program that hangs where the page is.
const here = page => page.evaluate(`(() => { const s = ${STAGE}, m = s.middle; if (!m?.running.frames) return null; const {pixel} = s.grid(), {columns, rows, width} = m.running.grid;
    return {id: m.running.id, frames: m.running.frames, beside: !!m.running.worker, failed: m.running.failed ?? null, left: m.x / pixel, top: m.y / pixel,
            right: (m.x + columns * width) / pixel, bottom: (m.y + rows * width * 2) / pixel, x: (m.x + columns * width / 2) / pixel, y: (m.y + rows * width) / pixel}; })()`);
// Where a piece of the front's own text stands in the window.
const text = (page, what) => page.evaluate(`(() => { const s = ${STAGE}, t = s.text, at = s.grid(), want = [...${JSON.stringify(what)}].map(c => c.codePointAt(0));
    for (let i = 0; i + want.length <= t.scalars.length; i++) if (want.every((c, k) => t.scalars[i + k] === c))
        return {x: (at.x + (i % t.columns + want.length / 2) * at.unit) / at.pixel, y: (Math.floor(i / t.columns) + 0.5) * at.unit * 2 / at.pixel};
    return null; })()`);
const found = async (page, what) => { for (let i = 0; i < 40; i++) { const at = await text(page, what); if (at) return at; await wait(100); } return null; };
async function front({reduced = false, touch = false, width = 1280, height = 900} = {}) {
    const page = await browser.page('about:blank', {width, height});
    if (reduced) await page.call('Emulation.setEmulatedMedia', {features: [{name: 'prefers-reduced-motion', value: 'reduce'}]});
    if (touch) await page.call('Emulation.setTouchEmulationEnabled', {enabled: true, maxTouchPoints: 1});
    await page.call('Page.navigate', {url: base});
    await page.waitFor(`${STAGE}?.at > 1000 && ${STAGE}.pictures > 0`, 90000);
    return page;
}
const focus = page => page.evaluate(`document.querySelector('.story canvas').focus({preventScroll: true})`);
const click = async (page, {x, y}) => { await page.mouse('mouseMoved', x, y, {button: 'none'}); await page.mouse('mousePressed', x, y); await page.mouse('mouseReleased', x, y); };
const played = page => page.evaluate(`${STAGE}.played`);
const plays = (page, yes = true) => page.waitFor(`${STAGE}.played === ${yes}`, 15000).then(() => true, () => false);
const press = async (page, key, code, windowsVirtualKeyCode, text) => {
    await page.key(text ? 'keyDown' : 'rawKeyDown', {key, code, windowsVirtualKeyCode, ...(text ? {text} : {})});
    await page.key('keyUp', {key, code, windowsVirtualKeyCode});
};
const still = async page => { for (let was = -1, n = 0; n < 5; await wait(100)) { const now = await page.evaluate('scrollY'); n = now === was ? n + 1 : 0; was = now; } };
// A picture begun after now. A key goes one stop on from where the page's last picture was, and the page sets out with the next
// one: a page that stands still may not have set out yet, and on a slow machine that is for long.
const drawn = async page => { const n = await page.evaluate(`${STAGE}.pictures`); await page.waitFor(`${STAGE}.pictures > ${n} + 1`, 20000); };
// Scrolled to the stop of a program by the page's own keys, and the program has come.
async function to(page, piece) {
    await focus(page);
    const want = piece ? story.stops.findIndex(stop => stop.piece === piece) : 0;
    await page.evaluate(`window.arrived ??= (addEventListener('scrollend', () => ++window.arrived), 0)`);
    await press(page, 'Home', 'Home', 36);
    await page.waitFor(`${STAGE}.where() < 0.01`, 20000);
    await still(page);
    await drawn(page);
    for (let i = 0; i < want; i++) {
        const was = await page.evaluate('window.arrived');
        await press(page, 'ArrowDown', 'ArrowDown', 40);
        await page.waitFor(`window.arrived > ${was}`, 20000);
        await drawn(page);
    }
    if (!piece) return null;
    await page.waitFor(`${STAGE}.middle?.running.id === '${piece}' && ${STAGE}.middle.running.frames > 2`, 60000);
    await wait(900);
    return here(page);
}
const errorsOf = page => page.logs.filter(line => /^(exception|error)/.test(line));

// The first of the programs, as a visitor comes to it, plays it and leaves it.
async function visit() {
    const page = await front();
    expect(await page.evaluate(`${STAGE}.painter`) === 'LayerCanvas', 'the front is drawn with WebGL2');
    const long = await page.evaluate(`[document.querySelector('.story').offsetHeight / innerHeight, ${STAGE}.app.scrollLength]`);
    expect(Math.abs(long[0] - long[1] - 1) < 0.1, `the page is as long as the program asks for: ${long.map(v => v.toFixed(1))} windows`);
    // The exhibits come early, but never before the front itself has; Argand Stage, the largest, not for the top at all.
    const asked = await page.evaluate(`Object.fromEntries(performance.getEntriesByType('resource').reverse().map(r => [r.name.match(/(front|play|studio)\\.wasm/)?.[1], [r.startTime, r.responseEnd]]))`);
    expect(asked.front && (!asked.play || asked.play[0] >= asked.front[1]),
        `a program that hangs further down does not hold up the top of the page: ${JSON.stringify([asked.front, asked.play])}`);
    expect(!asked.studio, 'and the largest is not fetched for the top of the page');

    // A little scrolling is a little of the way: it does not jump from one part to the next.
    const cells = () => page.evaluate(`${STAGE}.text.data.slice().join()`);
    const top = await cells();
    await page.evaluate(`scrollTo({top: innerHeight * 0.9, behavior: 'instant'})`);
    await wait(900);
    const inside = await page.evaluate(`[scrollY / innerHeight, ${STAGE}.app.scrollLength]`);
    expect(await cells() !== top && inside[0] < 1, 'the scroll moves the picture on the way to the next part');

    const there = await to(page, 'orrery');
    expect(there?.beside && !there.failed, 'the program that hangs there runs in a thread of its own');
    expect(there.left >= 0 && there.top >= 0 && there.right <= 1280 && there.bottom <= 900, `the whole of it is in the window: ${[there.left, there.top, there.right, there.bottom].map(Math.round)}`);
    const calls = await page.evaluate(`(() => { const s = ${STAGE}; return [s.layers.calls, s.layers.grids.size]; })()`);
    expect(calls[0] >= 2 && calls[0] <= calls[1], `one draw for each terminal and none besides: ${calls}`);
    const shapes = () => page.evaluate(`[...${STAGE}.middle.running.grid.scalars].filter(c => c >= 0x2580 && c <= 0x259f || c >= 0x1fb00 && c <= 0x1fbff || c >= 0x1cd00 && c <= 0x1cfff || c >= 0x25e2 && c <= 0x25e5).length`);
    for (let i = 0; i < 50 && await shapes() <= 200; i++) await wait(100);        // the model is late, and so is the next one
    const parts = await shapes();
    expect(parts > 200, `Fashionably Late is drawn in parts of cells: ${parts} of them`);

    // V chooses what all of it is drawn with, the program too.
    const dots = () => page.evaluate(`[...${STAGE}.middle.running.grid.scalars].filter(c => c > 0x2800 && c <= 0x28ff).length`);
    const name = await found(page, 'braille');
    expect(!!name, 'the ways to draw are named in a row');
    if (name) await click(page, name);
    const dotted = await page.waitFor(`[...${STAGE}.middle.running.grid.scalars].filter(c => c > 0x2800 && c <= 0x28ff).length > 200`, 15000).then(() => true, () => false);
    expect(dotted, `a press on one draws the program with it too: ${await dots()} characters of dots`);
    const back = await found(page, 'default');
    if (back) await click(page, back);

    // The graphics card's context is lost and comes back: everything is made again, and the page goes on.
    const drawn = await page.evaluate(`(async () => { const s = ${STAGE}, lose = s.layers.gl.getExtension('WEBGL_lose_context');
        lose.loseContext(); await new Promise(r => setTimeout(r, 300)); lose.restoreContext(); await new Promise(r => setTimeout(r, 1500));
        const a = s.pictures; await new Promise(r => setTimeout(r, 1500)); return [a, s.pictures, s.layers.gl.getError(), s.dead ?? false, s.layers.lost]; })()`);
    expect(drawn[1] > drawn[0] && drawn[2] === 0 && !drawn[3] && !drawn[4], `after a lost context the page is drawn again: ${JSON.stringify(drawn)}`);
    if (pictures) await page.screenshot(join(pictures, 'after-a-lost-context.png'));

    // The wheel scrolls past one that is not played. A drag turns the model and plays it; then the wheel is its own.
    const model = () => page.evaluate(`[...${STAGE}.middle.running.grid.scalars].join()`), told = () => page.evaluate(`${STAGE}.middle.running.told`);
    const scroll = () => page.evaluate('scrollY'), wheel = deltaY => page.call('Input.dispatchMouseEvent', {type: 'mouseWheel', x: there.x, y: there.y, deltaX: 0, deltaY});
    const quiet = await told(), stood = await scroll();
    await wheel(60);
    await wait(600);
    expect((await told()).wheel === quiet.wheel && await scroll() > stood, 'the wheel scrolls the page past one that is not played');
    await wheel(-60);
    await still(page);
    const was = await model();
    await page.mouse('mouseMoved', there.x, there.y, {button: 'none'});
    await page.mouse('mousePressed', there.x, there.y);
    for (let i = 1; i <= 6; i++) await page.mouse('mouseMoved', there.x + i * 20, there.y);
    await page.mouse('mouseReleased', there.x + 120, there.y);
    await wait(500);
    const before = await scroll();
    expect(await played(page) && await model() !== was, 'a drag is Fashionably Late\'s, and plays it');
    await wheel(120);
    await wait(500);
    expect((await told()).wheel > quiet.wheel && await scroll() === before, 'and then the wheel is its own');
    await press(page, 'ArrowRight', 'ArrowRight', 39);
    await wait(700);
    expect(await scroll() === before, 'and the arrow keys');
    const ended = await page.evaluate(`${STAGE}.middle.running.made`);
    for (const type of ['rawKeyDown', 'keyUp']) await page.key(type, {key: 'c', code: 'KeyC', windowsVirtualKeyCode: 67, modifiers: 2});
    expect(await page.waitFor(`${STAGE}.middle?.running.made !== ${ended} && ${STAGE}.middle?.running.frames > 2`, 30000).then(() => true, () => false), 'one that was left with Ctrl+C starts again');
    await press(page, 'Escape', 'Escape', 27);
    expect(await plays(page, false), 'Escape gives the keys back');
    await press(page, 'Enter', 'Enter', 13);
    expect(await plays(page), 'Enter plays it');
    await page.evaluate(`document.querySelector('.story canvas').blur()`);
    expect(await plays(page, false), 'and it is left when the page\'s focus goes elsewhere');

    // One program runs at a time, and what has gone from view rests.
    await to(page, 'signal');
    const counts = () => page.evaluate(`[...${STAGE}.slots.values(), ...${STAGE}.resting].map(r => [r.id, r.frames])`);
    await page.waitFor(`[...${STAGE}.slots.values()].every(r => r.clock >= 3000)`, 60000).catch(() => {});
    const first = new Map(await counts());
    await wait(2500);
    for (const [id, frames] of await counts()) {
        const sent = frames - (first.get(id) ?? 0);
        if (id === 'signal') expect(sent > 0, `${id}, which is here, runs: ${sent} pictures`); else expect(sent <= 1, `${id}, which is not, rests: ${sent} pictures`);
    }
    const link = await found(page, 'full window');
    expect(!!link, 'a link to the Gallery is under it');
    if (link) await click(page, link);
    const hash = await page.waitFor(`location.pathname.endsWith('/gallery/') && location.hash`, 30000).catch(() => null);
    expect(hash === '#signal', `which opens it there: ${hash}`);
    expect(!errorsOf(page).length, `no error is logged: ${errorsOf(page).slice(0, 3).join(' | ')}`);
    await page.close();
}

// Argand Stage shows itself, takes nothing a visitor does, and a press opens Argand Stage's page.
async function stage() {
    const page = await front({width: 1500});
    const there = await to(page, 'studio');
    const size = await page.evaluate(`[${STAGE}.middle.running.grid.columns, ${STAGE}.middle.running.grid.rows]`);
    expect(size[0] === 170 && size[1] === 50, `Argand Stage hangs at the size its demonstration is for: ${size}`);
    const screen = await screenOf(page);
    await wait(6000);
    expect(await screenOf(page) !== screen, 'and shows itself at work');
    await page.mouse('mouseMoved', there.x, there.y, {button: 'none'});
    if (pictures) await page.screenshot(join(pictures, 'studio.png'));
    await click(page, there);
    const arrived = await page.waitFor(`location.pathname.endsWith('/stage/') && document.querySelector('.stage')?.dataset.state === 'running'`, 60000).then(() => true, () => false);
    expect(arrived, `a press opens Argand Stage's page: ${await page.evaluate('location.pathname')}`);
    expect(!errorsOf(page).length, `no error is logged there either: ${errorsOf(page).slice(0, 3).join(' | ')}`);
    await page.close();
}

// The front hangs in a window of itself: the same program, beside the page, which goes from part to part by itself
// there, and which the arrows move once it is played.
async function itself() {
    const page = await front({width: 1500});
    const there = await to(page, 'front');
    expect(!!there?.beside && !there.failed, `the front runs in a window of itself, beside the page: ${JSON.stringify(there && {beside: there.beside, failed: there.failed})}`);
    const inner = await screenOf(page);
    if (pictures) await page.screenshot(join(pictures, 'front-in-itself.png'));
    await wait(6500);
    expect(await screenOf(page) !== inner, 'and goes on by itself');
    if (pictures) await page.screenshot(join(pictures, 'front-in-itself-later.png'));
    await click(page, there);
    expect(await plays(page), 'a press plays it');
    const keysBefore = (await page.evaluate(`${STAGE}.middle.running.told`)).key, scrolledBefore = await scrollOf(page);
    await press(page, 'ArrowDown', 'ArrowDown', 40);
    await wait(700);
    expect((await page.evaluate(`${STAGE}.middle.running.told`)).key > keysBefore && await scrollOf(page) === scrolledBefore, 'and then the arrow keys are its own, not the page\'s');
    expect(!errorsOf(page).length, `no error is logged: ${errorsOf(page).slice(0, 3).join(' | ')}`);
    await page.close();
}

async function rest() {
    // A finger: scrolling past the program opens nothing, a tap on it plays it.
    let page = await front({touch: true});
    let there = await to(page, 'orrery');
    const finger = (type, y) => page.call('Input.dispatchTouchEvent', {type, touchPoints: type === 'touchEnd' ? [] : [{x: there.x, y}]});
    const from = await scrollOf(page);
    await finger('touchStart', there.y);
    for (let i = 1; i <= 10; i++) await finger('touchMove', there.y - i * 15);
    await finger('touchEnd');
    await wait(800);
    expect(!await played(page) && await page.evaluate('location.pathname') === '/', 'a finger that scrolls past it opens nothing');
    expect(await scrollOf(page) > from, 'and the page scrolls');
    there = await to(page, 'orrery');
    await finger('touchStart', there.y);
    await finger('touchEnd');
    expect(await plays(page) && await page.evaluate('location.pathname') === '/', 'a tap plays it where it hangs');
    await page.close();

    // A machine that needs 600 ms for a picture shows fewer pictures of the same motion.
    page = await front();
    const [own, passed, shown] = await page.evaluate(`(async () => { const s = ${STAGE}, wait = ms => new Promise(r => setTimeout(r, ms));
        s.picture = t => { for (const from = performance.now(); performance.now() - from < 600;); return Object.getPrototypeOf(s).picture.call(s, t); };
        await wait(2000);
        const at = s.at, from = performance.now(), n = s.pictures;
        while (performance.now() - from < 6000 || s.pictures - n < 4) await wait(50);
        const result = [s.at - at, performance.now() - from, s.pictures - n];
        delete s.picture;
        return result; })()`);
    expect(Math.abs(own / passed - 1) < 0.3, `a slow machine keeps the pace: ${Math.round(own)} ms of the program's time in ${Math.round(passed)} ms, with ${shown} pictures`);
    await page.close();

    // Less motion: the top stands, and there is nothing between two parts but the one or the other.
    page = await front({reduced: true});
    await wait(1500);
    const rest = await page.evaluate(`(async () => { const s = ${STAGE}, sky = s.text.data.slice(), a = s.pictures; await new Promise(r => setTimeout(r, 2500)); return [sky.every((v, i) => v === s.text.data[i]), s.pictures - a]; })()`);
    expect(rest[0], `with less motion the top stands still: ${rest[1]} pictures in two and a half seconds`);
    const kinds = new Set();
    for (let i = 0; i <= 12; i++) { await page.evaluate(`scrollTo({top: innerHeight * ${(i * 0.2).toFixed(1)}, behavior: 'instant'})`); await wait(250); kinds.add(await textOf(page)); }
    expect(kinds.size <= 3, `and scrolling goes from one part to the next with nothing in between: ${kinds.size} pictures`);
    await page.close();
}

try {
    for (const [name, run] of Object.entries(PARTS)) if (only === null || only === name) await run();
} finally {
    await browser.close();
    server.close();
}
function screenOf(page) { return page.evaluate(`[...${STAGE}.middle.running.grid.scalars].join()`); }
function textOf(page) { return page.evaluate(`[...${STAGE}.text.scalars].join()`); }
function scrollOf(page) { return page.evaluate('scrollY'); }
if (failures.length) { console.log(`${failures.length} failed`); process.exit(1); }
console.log(`front page${only ? ` (${only})` : ''}: ok`);

// The programs on the front page while they are not there yet, in headless Chrome against the built site: on a slow line,
// on one that breaks, and when a program does not start. A place whose program is missing says so, how far it is and what
// to do, and invites nobody to use what cannot be used.
//   node site/test/slow-programs.mjs DIST_DIR [--only PART-OF-A-NAME]
// It serves DIST_DIR itself on a free local port, as slowly as each check asks. Exits 1 with the reasons when one fails.
import {readFileSync, statSync} from 'node:fs';
import {createServer} from 'node:http';
import {extname, join, normalize, resolve} from 'node:path';
import {pathToFileURL} from 'node:url';
import {gzipSync} from 'node:zlib';
import {launch} from '../../tools/gallery/chrome.mjs';
import {storyOf} from '../pages.mjs';

const dist = process.argv[2] ?? 'dist-site', only = process.argv.indexOf('--only') < 0 ? '' : process.argv[process.argv.indexOf('--only') + 1];
const types = {'.html': 'text/html', '.js': 'text/javascript', '.mjs': 'text/javascript', '.css': 'text/css', '.wasm': 'application/wasm',
               '.json': 'application/json', '.png': 'image/png', '.svg': 'image/svg+xml', '.woff2': 'font/woff2'};
const wait = ms => new Promise(r => setTimeout(r, ms));

// What the server does with a file, by its name: 'fail' answers 503, 'break' ends in the middle, 'empty' is a program with
// nothing in it, and a number is the milliseconds it takes. asked: each request, and when.
let does = {}, asked = [];
const packed = new Map(), read = file => { if (!packed.has(file)) { const whole = readFileSync(file); packed.set(file, {whole, small: gzipSync(whole)}); } return packed.get(file); };
const server = createServer(async (request, response) => {
    const path = decodeURIComponent(new URL(request.url, 'http://local').pathname), name = path.split('/').pop();
    let file = join(dist, normalize(path).replace(/^(\.\.[\/\\])+/, ''));
    asked.push({name, at: Date.now()});
    const how = does[name];
    try {
        if (statSync(file).isDirectory()) file = join(file, 'index.html');
        if (how === 'fail') { response.writeHead(503); response.end(); return; }
        const type = {'content-type': types[extname(file)] ?? 'application/octet-stream', 'cache-control': 'no-store'};
        if (how === 'empty') { response.writeHead(200, type); response.end(Buffer.from([0, 0x61, 0x73, 0x6d, 1, 0, 0, 0])); return; }
        // Packed, as a real server sends it: what a browser is told to expect is then not what it counts.
        const {whole, small} = read(file), body = extname(file) === '.wasm' ? small : whole;
        response.writeHead(200, {...type, 'content-length': body.length, ...(body === small ? {'content-encoding': 'gzip'} : {})});
        if (how === undefined) { response.end(body); return; }
        const parts = 24, each = Math.ceil(body.length / parts);
        for (let i = 0; i < parts && !response.destroyed; i++) {
            if (how === 'break' && i === parts / 2) { response.destroy(); return; }
            response.write(body.subarray(i * each, (i + 1) * each));
            await wait(how === 'break' ? 20 : how / parts);
        }
        response.end();
    } catch { if (!response.headersSent) response.writeHead(404); response.end(); }
});
await new Promise(resolve => server.listen(0, '127.0.0.1', resolve));
const base = `http://127.0.0.1:${server.address().port}/`;
const requests = name => asked.filter(a => a.name === name).length;

const failures = [];
const expect = (condition, message, found = '') => { console.log(`${condition ? 'ok  ' : 'FAIL'} ${message}${condition ? '' : `: ${found}`}`); if (!condition) failures.push(message); };
const browser = await launch({width: 1280, height: 900, scale: 1});
const STAGE = `document.querySelector('.story .stage')?.stage`;
const story = storyOf(readFileSync(new URL('../../apps/front/story.h', import.meta.url), 'utf8'));
const programs = story.stops.map(stop => stop.piece).filter(Boolean);
const packedIn = piece => (piece === 'studio' ? 'studio.wasm' : piece === 'front' ? 'front.wasm' : 'play.wasm');

// Keeps what stands in the place of the program that is here, whenever it changes: what the front has written into it and
// under it, whether all of it is in the window, and whether the program has drawn anything.
const WATCH = `(() => {
    const s = ${STAGE}, before = s.options.onframe;
    window.kept = [];
    s.options.onframe = frame => {
        before?.(frame);
        const n = s.places, head = (n?.length ?? 0) % 8, {columns, rows} = s.grid(), t = s.text;
        if (!n || t.columns !== columns) return;
        for (let i = head; i + 8 <= n.length; i += 8) {
            if (!n[i + 7]) continue;
            const [slot, piece, x, y, w, h] = n.subarray(i, i + 8), line = (row, from, to) => row < 0 || row >= rows ? '' : String.fromCodePoint(...Array.from({length: to - from}, (_, k) => { const c = t.scalars[row * columns + from + k]; return !c || (c >= 0x2500 && c < 0x2800) || c > 0x2e7f ? 32 : c; })).replace(/\\s+/g, ' ').trim();
            const running = s.slots.get(slot), whole = y >= 1 && y + h + 1 < rows && x >= 1 && x + w < columns;
            const now = {at: Date.now(), piece: s.app.name(piece), whole, drawn: !!running?.frames && !running.failed,
                         words: whole ? Array.from({length: h}, (_, r) => line(y + r, x, x + w)).filter(Boolean).join(' | ') : '', foot: line(y + h + 1, Math.max(0, x - 1), Math.min(columns, x + w + 1))};
            const last = kept[kept.length - 1];
            if (!last || ['piece', 'whole', 'drawn', 'words', 'foot'].some(k => last[k] !== now[k])) kept.push(now);
        }
    };
})()`;
async function open({how = {}, reduced = false, saving = false, before = ''} = {}) {
    does = how; asked = [];
    const page = await browser.page('about:blank', {width: 1280, height: 900});
    if (reduced) await page.call('Emulation.setEmulatedMedia', {features: [{name: 'prefers-reduced-motion', value: 'reduce'}]});
    if (saving) await page.call('Page.addScriptToEvaluateOnNewDocument', {source: `Object.defineProperty(navigator, 'connection', {configurable: true, value: {saveData: true}});`});
    if (before) await page.call('Page.addScriptToEvaluateOnNewDocument', {source: before});
    await page.call('Page.navigate', {url: base});
    await page.waitFor(`${STAGE}?.places && ${STAGE}.pictures > 0`, 90000);
    await page.evaluate(WATCH);
    return page;
}
// Where each stop is on the page, in windows: where the front's own arrow asks to be taken.
const places = [0];
{
    const {App, KEY} = await import(pathToFileURL(resolve(dist, 'js', 'host.mjs')).href);
    const app = await App.start(await WebAssembly.compile(readFileSync(join(dist, 'wasm', 'front.wasm'))));
    let t = 0;
    const settle = place => { for (let i = 0; i < 60; i++) { app.scrolled(place); app.change(t += 5e4, 144, 62); } };
    for (settle(0); places.length < story.stops.length; settle(places.at(-1))) {
        app.key(KEY.ArrowDown);
        app.change(t += 5e4, 144, 62);
        places.push(app.scrollWanted());
    }
}
const jump = (page, piece) => page.evaluate(`(() => { kept.length = 0; scrollTo(0, ${places[story.stops.findIndex(stop => stop.piece === piece)]} * ${STAGE}.el.clientHeight); return Date.now(); })()`);
const seen = (page, piece) => page.evaluate(`kept.filter(k => k.piece === ${JSON.stringify(piece)})`);
const drawn = (page, piece, ms = 60000) => page.waitFor(`kept.some(k => k.piece === ${JSON.stringify(piece)} && k.drawn && k.whole)`, ms).then(() => true, () => false);
const says = (page, what, where = 'words', ms = 15000) => page.waitFor(`${what}.test(kept[kept.length - 1]?.${where} ?? '')`, ms).then(() => true, () => false);
const show = list => JSON.stringify(list.slice(0, 6));
const percents = list => list.map(k => Number(k.words.match(/(\d+)%/)?.[1] ?? NaN)).filter(n => !Number.isNaN(n));
const parts = [];
const part = (name, body) => { if (name.includes(only)) parts.push([name, body]); };

// Every place that a program hangs in, each with a page of its own, for the programs are in few files.
for (const piece of programs) part(`slow: ${piece}`, async () => {
    const page = await open({how: {[packedIn(piece)]: piece === 'front' ? undefined : 3000}}), from = await jump(page, piece);
    expect(await drawn(page, piece), `${piece}: it is there in the end`, show(await seen(page, piece)));
    await wait(300);
    const all = await seen(page, piece), missing = all.filter(k => k.whole && !k.drawn);
    const bare = missing.filter(k => !/Loading|Starting/.test(k.words)), invites = all.filter(k => !k.drawn && /Click to/.test(k.foot));
    expect(!bare.length, `${piece}: its place never stands empty without a word`, show(bare));
    expect(!invites.length, `${piece}: nobody is asked to use it before it can be used`, show(invites));
    if (piece !== 'front') {
        // The page glides to where it is sent, and how long that takes is its own affair: the half second counts from
        // the first picture that has the whole place in it.
        const came = all.find(k => k.whole), first = missing.find(k => /Loading/.test(k.words)), went = percents(missing);
        expect(first && first.at - came.at < 500, `${piece}: its place says that it loads within half a second`,
               first ? `${first.at - came.at} ms after it came into view, ${came.at - from} ms after the page was sent there` : 'never');
        expect(new Set(went).size >= 3 && went.every((n, i) => n <= 100 && (!i || n >= went[i - 1])), `${piece}: and how far it is`, went.join(', '));
    }
    const foot = all.at(-1)?.foot ?? '';
    expect(piece === 'studio' ? /Click to open/.test(foot) : piece === 'build-argand-now' ? /recorded build/.test(foot) : /Click to use/.test(foot), `${piece}: once it is there, the line under it says what it is for`, foot);
    await page.close?.();
});

part('a slow line', async () => {
    const page = await open({before: `delete window.requestIdleCallback; delete Window.prototype.requestIdleCallback;`, how: {}});
    does = {};
    await page.call('Network.emulateNetworkConditions', {offline: false, latency: 150, downloadThroughput: 200000, uploadThroughput: 90000});
    await jump(page, 'orrery');
    expect(await drawn(page, 'orrery', 90000), 'at 200 KB a second the model comes');
    const bare = (await seen(page, 'orrery')).filter(k => k.whole && !k.drawn && !/Loading|Starting/.test(k.words));
    expect(!bare.length, 'and until then its place says so', show(bare));
    await page.close?.();
});

part('less motion', async () => {
    const page = await open({reduced: true, how: {'play.wasm': 3000}});
    await jump(page, 'orrery');
    expect(await drawn(page, 'orrery'), 'with less motion the program comes too');
    expect(await says(page, '/Click to use/', 'foot'), 'with less motion the line under it changes when it can be used', show((await seen(page, 'orrery')).slice(-3)));
    expect(new Set(percents(await seen(page, 'orrery'))).size >= 3, 'with less motion its place says how far it is', show(await seen(page, 'orrery')));
    await page.close?.();
});

// Nothing glides then: the first picture that has a place in it has the whole of it, as on a machine too slow to show the way
// there. What is said in the place is said in that picture, and not from the next.
part('its first picture', async () => {
    for (const piece of ['build-argand-now', 'orrery']) {
        const page = await open({reduced: true, how: {'play.wasm': 1500}});
        await jump(page, piece);
        expect(await drawn(page, piece), `${piece}, all at once: it is there in the end`, show(await seen(page, piece)));
        const all = await seen(page, piece), bare = all.filter(k => k.whole && !k.drawn && !/Loading|Starting/.test(k.words));
        expect(all[0]?.whole && !all[0].drawn, `${piece}, all at once: the first picture of it has the whole place`, show(all));
        expect(!bare.length, `${piece}, all at once: and says in it what is going on`, show(bare));
        await page.close?.();
    }
});

for (const [how, what] of [['fail', 'a server that refuses'], ['break', 'a line that breaks']]) part(what, async () => {
    const page = await open({how: {'play.wasm': how}});
    await jump(page, 'orrery');
    expect(await says(page, '/did not load/'), `${what}: the place says that it did not load`, show((await seen(page, 'orrery')).slice(-3)));
    expect(await says(page, '/Try again/'), `${what}: and offers to try again`, show((await seen(page, 'orrery')).slice(-3)));
    expect(requests('play.wasm') === 2, `${what}: after it has tried once more by itself`, `${requests('play.wasm')} requests`);
    expect(!(await seen(page, 'orrery')).some(k => /Click to use/.test(k.foot)), `${what}: and does not ask anybody to use it`);
    does = {};
    if (how === 'fail') {
        const at = await page.evaluate(`(() => { const s = ${STAGE}, t = s.text, at = s.grid(), want = [...'Try again'].map(c => c.codePointAt(0));
            for (let i = 0; i + want.length <= t.scalars.length; i++) if (want.every((c, k) => t.scalars[i + k] === c)) return {x: (at.x + (i % t.columns + 4) * at.unit) / at.pixel, y: (Math.floor(i / t.columns) + 0.5) * at.unit * 2 / at.pixel};
            return null; })()`);
        if (at) for (const kind of ['mouseMoved', 'mousePressed', 'mouseReleased']) await page.mouse(kind, at.x, at.y, kind === 'mouseMoved' ? {button: 'none'} : undefined);
    } else {
        await page.evaluate(`document.querySelector('.story canvas').focus({preventScroll: true})`);
        for (const kind of ['rawKeyDown', 'keyUp']) await page.key(kind, {key: 'Enter', code: 'Enter', windowsVirtualKeyCode: 13});
    }
    expect(await drawn(page, 'orrery'), `${what}: ${how === 'fail' ? 'a press on it' : 'Enter'} loads it, now that it can be had`, show((await seen(page, 'orrery')).slice(-3)));
    expect(!(await page.evaluate(`${STAGE}.played`)), `${what}: and that is not yet playing it`);
    await page.close?.();
});

part('it fails once', async () => {
    const page = await open({how: {'play.wasm': 'fail', 'parts.json': 'fail'}});
    await jump(page, 'parts/text');
    for (let i = 0; i < 400 && !(requests('play.wasm') && requests('parts.json')); i++) await wait(25);
    does = {};
    expect(await drawn(page, 'parts/text'), 'what failed once comes by itself, the program and what it shows', show((await seen(page, 'parts/text')).slice(-3)));
    await page.close?.();
});

part('it does not start', async () => {
    const page = await open({how: {'play.wasm': 'empty'}});
    await jump(page, 'orrery');
    expect(await says(page, '/did not start/'), 'a program that does not start: its place says so', show((await seen(page, 'orrery')).slice(-3)));
    expect(await says(page, '/Try again/'), 'a program that does not start: it offers to try again', show((await seen(page, 'orrery')).slice(-3)));
    expect((await seen(page, 'orrery')).some(k => /once more/.test(k.words)), 'a program that does not start: it has tried once more by itself');
    expect(!(await seen(page, 'orrery')).some(k => /Click to use/.test(k.foot)), 'a program that does not start: nobody is asked to use it');
    does = {};
    await page.evaluate(`document.querySelector('.story canvas').focus({preventScroll: true})`);
    for (const kind of ['rawKeyDown', 'keyUp']) await page.key(kind, {key: 'Enter', code: 'Enter', windowsVirtualKeyCode: 13});
    expect(await drawn(page, 'orrery'), 'a program that does not start: another try takes the file anew', show((await seen(page, 'orrery')).slice(-3)));
    await page.close?.();
});

// When it is fetched.
part('early', async () => {
    let page = await open();
    for (let i = 0; i < 400 && !requests('play.wasm'); i++) await wait(25);
    expect(requests('play.wasm') === 1, 'the programs are asked for while the page still stands at its top', `${requests('play.wasm')} requests`);
    await wait(2000);
    expect(!requests('studio.wasm'), 'Argand Stage, the largest, is not, before somebody goes on');
    await jump(page, 'orrery');
    expect(await drawn(page, 'orrery'), 'and are used when somebody comes to them');
    for (let i = 0; i < 400 && !requests('studio.wasm'); i++) await wait(25);
    expect(requests('play.wasm') === 1 && requests('studio.wasm') === 1, 'each is asked for once', `${requests('play.wasm')} and ${requests('studio.wasm')}`);
    await page.close?.();
    page = await open({before: `delete window.requestIdleCallback; delete Window.prototype.requestIdleCallback;`});
    for (let i = 0; i < 400 && !requests('play.wasm'); i++) await wait(25);
    expect(requests('play.wasm') === 1, 'also in a browser that does not say when it rests', `${requests('play.wasm')} requests`);
    await page.close?.();
    page = await open({saving: true});
    await wait(4000);
    expect(!requests('play.wasm') && !requests('parts.json') && !requests('studio.wasm'), 'a visitor who saves data gets no program before its place', asked.map(a => a.name).join(' '));
    await jump(page, 'orrery');
    expect(await drawn(page, 'orrery'), 'and gets it there');
    await wait(1000);
    expect(!requests('studio.wasm'), 'and no other with it');
    await page.close?.();
});

// When the programs are fetched is the visitor's: chosen in the page, kept for the next visit, and changed while it runs.
part('when they are fetched', async () => {
    const any = () => ['play.wasm', 'parts.json', 'studio.wasm'].map(requests).join(' '), words = `kept[kept.length - 1]?.words ?? ''`;
    const press = async (page, key, code) => { await page.evaluate(`document.querySelector('.story canvas').focus({preventScroll: true})`);
        for (const type of ['rawKeyDown', 'keyUp']) await page.key(type, {key, code: key.length > 1 ? key : 'KeyP', windowsVirtualKeyCode: code, ...(key.length > 1 || type === 'keyUp' ? {} : {text: key})}); };
    const chosen = (page, is) => page.waitFor(`${STAGE}.when === ${is} && localStorage.getItem('argand-programs') === '${['', 'early', 'reached', 'asked'][is]}'`, 5000).then(() => true, () => false);
    let page = await open({saving: true});                          // nothing is on its way before the choice
    expect(await page.evaluate(`${STAGE}.when`) === 2, 'whose browser asks to save data has each program fetched at its place');
    await press(page, 'p', 80);
    expect(await chosen(page, 3), 'P chooses the next: only when asked, and the browser keeps it');
    await jump(page, 'orrery');
    expect(await page.waitFor(`/fetched when you ask/.test(${words})`, 15000).then(() => true, () => false), 'then its place says that it is fetched when somebody asks', show(await seen(page, 'orrery')));
    await wait(1500);
    expect(any() === '0 0 0', 'and nothing of it is fetched before', any());
    await press(page, 'Enter', 13);
    expect(await drawn(page, 'orrery'), 'Enter asks for it, and it comes');
    expect(any() === '1 0 0', 'that one alone', any());
    await jump(page, 'parts/charts');
    await page.waitFor(`/fetched when you ask/.test(${words})`, 15000).catch(() => {});
    expect(any() === '1 0 0', 'the next waits to be asked for too', any());
    await press(page, 'p', 80);
    expect(await chosen(page, 1), 'the next choice is early again, while the page runs');
    expect(await drawn(page, 'parts/charts'), 'and what waited comes by itself', show(await seen(page, 'parts/charts')));
    for (let i = 0; i < 400 && !requests('studio.wasm'); i++) await wait(25);
    expect(any() === '1 1 1', 'with all the others, each asked for once', any());
    await press(page, 'p', 80);
    expect(await chosen(page, 2), 'and the next is when they are reached');
    await page.close?.();
    page = await open();                                            // the same browser on another visit
    expect(await page.evaluate(`${STAGE}.when`) === 2, 'the next visit has what was chosen');
    await wait(3000);
    expect(any() === '0 0 0', 'nothing is fetched at the top of the page', any());
    await jump(page, 'orrery');
    expect(await drawn(page, 'orrery') && any() === '1 0 0', 'and the program that is reached is, alone', any());
    await page.evaluate(`localStorage.removeItem('argand-programs')`);
    await page.close?.();
});

try {
    for (const [name, body] of parts) {
        const began = Date.now();
        try { await body(); } catch (error) { expect(false, name, error.message); }
        console.log(`     ${name}: ${((Date.now() - began) / 1000).toFixed(1)} s`);
    }
} finally { await browser.close(); server.close(); }
console.log(failures.length ? `${failures.length} failed` : 'the programs of the front page: all right');
process.exit(failures.length ? 1 : 0);

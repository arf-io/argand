// The keys that an application names are pressed by a finger, in headless Chrome against the built site, in a window as wide
// as a telephone: in the Gallery's Orrery "n p model" goes on to the next model and back, as far as the mirror ball, and
// "m mirror" goes through how clear its mirror is. Each is as large as a finger, 44 pixels, however small it is drawn.
//   node site/test/hints.mjs DIST_DIR [--pictures DIR]
// It serves DIST_DIR itself on a free local port. Exits 1 with the reasons when a check fails.
import {readFileSync, statSync} from 'node:fs';
import {createServer} from 'node:http';
import {extname, join, normalize} from 'node:path';
import {launch} from '../../tools/gallery/chrome.mjs';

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

const STAGE = `document.querySelector('.stage')?.stage`, FINGER = 44, COMES = 2500;
// Where words stand in the window, in the page's pixels, and how large a cell is; null when they are not on the screen.
const place = words => `(() => { const s = ${STAGE}, f = s?.app?.shown; if (!f) return null;
    const r = s.canvas.getBoundingClientRect(), wide = r.width / f.columns, high = r.height / f.rows, want = [...${JSON.stringify(words)}].map(c => c.codePointAt(0));
    for (let i = 0; i + want.length <= f.columns * f.rows; i++) if (i % f.columns + want.length <= f.columns && want.every((c, k) => f.cells[(i + k) * 4] === c))
        return {x: r.left + i % f.columns * wide, y: r.top + (Math.floor(i / f.columns) + 0.5) * high, wide, high};
    return null; })()`;
// What the panel says beside a word: "model  1 / 12", "mirror  clear"; null when it has no such row.
const WORDS = {model: '[0-9]+', mirror: 'clear|soft|off'};
const says = word => `(() => { const f = ${STAGE}?.app?.shown; if (!f) return null;
    for (let y = 0; y < f.rows; y++) { const row = Array.from({length: f.columns}, (_, x) => String.fromCodePoint(f.cells[(y * f.columns + x) * 4] || 32)).join('') + ' ';
        const m = /(?:^| )${word} {2,}(${WORDS[word]}) /.exec(row); if (m) return m[1]; }
    return null; })()`;

for (const width of [360, 390]) {
    const browser = await launch({width: 600, height: 844, scale: 2});
    try {
        const page = await browser.page('about:blank', {width, height: 844});
        await page.call('Emulation.setDeviceMetricsOverride', {width, height: 844, deviceScaleFactor: 2, mobile: true});
        await page.call('Emulation.setTouchEmulationEnabled', {enabled: true, maxTouchPoints: 1});
        await page.call('Page.navigate', {url: `${base}gallery/#orrery`});
        const touch = async (x, y) => {
            await page.call('Input.dispatchTouchEvent', {type: 'touchStart', touchPoints: [{x, y}]});
            await page.call('Input.dispatchTouchEvent', {type: 'touchEnd', touchPoints: []});
        };
        // What a word of the panel says once it is another than it was.
        const turned = (word, was) => page.waitFor(`(() => { const is = ${says(word)}; return is && is !== '${was}' && is; })()`, 8000).catch(() => null);
        const model = await page.waitFor(says('model'), 90000), next = await page.waitFor(place('n p model'), 20000).catch(() => null);
        expect(next, `${width} px: the Orrery names the keys of its models`);
        if (!next) continue;
        console.log(`     a cell is ${next.wide.toFixed(1)} by ${next.high.toFixed(1)} px`);
        // Half a finger above the middle of the line, less a cell for its rounding, is still the hint.
        const above = FINGER / 2 - next.high, high = `${above.toFixed(0)} px above its line`;
        await touch(next.x + next.wide / 2, next.y);
        let shown = await turned('model', model);
        expect(Number(shown) === Number(model) + 1, `${width} px: a finger on "n" shows the next model (${model}, then ${shown})`);
        await touch(next.x + next.wide * 2.5, next.y - above);
        const back = await turned('model', shown);
        expect(back === model, `${width} px: a finger on "p", ${high}, shows the one before (${shown}, then ${back})`);
        // On to the mirror ball: the model whose panel says how clear its mirror is. A model that comes in goes over the panel for
        // some pictures, so one look would miss it, and go round through all twelve: every picture is looked at until it has come.
        const clear = () => page.evaluate(`new Promise(done => { let first = null, pictures = 0; const look = at => { first ??= at; const is = ${says('mirror')};
            if (is || at - first > ${COMES} && ++pictures > 8) done(is); else requestAnimationFrame(look); }; requestAnimationFrame(look); })`);
        shown = back;
        for (let i = 0; shown && i < 12 && !(await clear()); i++) { await touch(next.x + next.wide / 2, next.y); shown = await turned('model', shown); }
        const mirror = await page.waitFor(place('m mirror'), 8000).catch(() => null), seen = [await clear()];
        expect(mirror && seen[0], `${width} px: a finger gets to the mirror ball, model ${shown}, and its hint "m mirror" is there`);
        if (!mirror || !seen[0]) continue;
        if (pictures) await new Promise(done => setTimeout(done, 2500));      // the ball flies in
        if (pictures) await page.screenshot(join(pictures, `hints-phone-${width}.png`));
        // Where the hints take two rows the nearer one is meant between them, so a finger has its room on the other side.
        const second = mirror.y > next.y + 1, beside = second ? mirror.y + above : mirror.y - above;
        for (const y of [mirror.y, beside, mirror.y]) { await touch(mirror.x + mirror.wide / 2, y); seen.push(await turned('mirror', seen.at(-1))); }
        expect(seen.join() === 'clear,soft,off,clear', `${width} px: a finger on "m mirror", on its line and ${above.toFixed(0)} px ${second ? 'below' : 'above'} it, goes through its settings (${seen.join(', ')})`);
    } finally { await browser.close(); }
}
server.close();
console.log(failed ? `${failed} failed` : 'all passed');
process.exit(failed ? 1 : 0);

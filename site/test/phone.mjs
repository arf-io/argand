// The site on a telephone, in headless Chrome against the built site: at three widths and pixel ratios of 2 and 3 the
// first page has as many cells as its window holds, no line of it is cut, its menu stands whole and a finger opens what it
// touches. Each is looked at twice: in a browser whose screen has that ratio, and in one that emulates it,
// where the size the browser tells in device pixels is another than the page's times the ratio.
//   node site/test/phone.mjs DIST_DIR [--ratio 2|3] [--pictures DIR]      with --ratio, only the looks at that one
// It serves DIST_DIR itself on a free local port. Exits 1 with the reasons when a check fails.
import {readFileSync, statSync} from 'node:fs';
import {createServer} from 'node:http';
import {extname, join, normalize} from 'node:path';
import {launch} from '../../tools/gallery/chrome.mjs';
import {storyOf} from '../pages.mjs';

const dist = process.argv[2] ?? 'dist-site', pictures = process.argv.indexOf('--pictures') < 0 ? null : process.argv[process.argv.indexOf('--pictures') + 1];
const ratios = process.argv.includes('--ratio') ? [Number(process.argv[process.argv.indexOf('--ratio') + 1])] : [2, 3];
if (ratios.some(ratio => ratio !== 2 && ratio !== 3)) { console.error('--ratio is 2 or 3'); process.exit(2); }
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
const failures = [];
const expect = (condition, message) => { console.log(`${condition ? 'ok  ' : 'FAIL'} ${message}`); if (!condition) failures.push(message); };

const HEIGHT = 844, STAGE = `document.querySelector('.story .stage')?.stage`;
const story = storyOf(readFileSync(new URL('../../apps/front/story.h', import.meta.url), 'utf8')), FIRST = story.stops.findIndex(stop => stop.piece);
// The names of the languages stand further apart where there are 60 columns.
const names = columns => columns >= 60 ? 'C  ·  Rust  ·  Go  ·  Python  ·  TypeScript' : 'C, Rust, Go, Python, TypeScript';
const LINES = ['Graphics in terminal characters', 'ARGAND IS BUILT WITH ARGAND', "It's fun, seriously. It's seriously fun.", 'drawn with'];
const MENU = ['gallery', 'stage', 'docs', 'source'];
// Where a line stands in the window, in the page's pixels; null when it is not there whole.
const place = what => `(() => { const s = ${STAGE}, t = s?.text, at = s?.grid(), want = [...${JSON.stringify(what)}].map(c => c.codePointAt(0));
    if (!t?.scalars) return null;
    for (let i = 0; i + want.length <= t.scalars.length; i++) if (i % t.columns + want.length <= t.columns && want.every((c, k) => t.scalars[i + k] === c))
        return {left: (at.x + i % t.columns * at.unit) / at.pixel, right: (at.x + (i % t.columns + want.length) * at.unit) / at.pixel, y: (Math.floor(i / t.columns) + 0.5) * at.unit * 2 / at.pixel};
    return null; })()`;

// What everything is drawn with: one of them stands between two arrows, for all have no room beside each other.
// The sky's blocks beside it are read as blanks: many of them are two places long in a string, and the bar would seem to move.
const DRAWN = ['default', 'cells', 'blocks', 'sextants', 'octants', 'wedges', 'braille', 'alpha'];
const BAR = `(() => { const s = ${STAGE}, t = s?.text, at = s?.grid(); if (!t?.scalars) return null;
    for (let y = 0; y * t.columns < t.scalars.length; y++) { const row = [...t.scalars.slice(y * t.columns, (y + 1) * t.columns)].map(c => c > 32 && c < 0x2500 ? String.fromCodePoint(c) : ' ').join('');
        const m = /drawn with +(\\u2039) +(\\w+) +(\\u203a)/.exec(row); if (!m) continue;
        const x = c => (at.x + (c + 0.5) * at.unit) / at.pixel, left = row.indexOf(m[1], m.index), right = row.indexOf(m[3], left);
        return {is: m[2], columns: right - left, left: x(left), right: x(right), y: (y + 0.5) * at.unit * 2 / at.pixel}; }
    return null; })()`;

async function look(ratio, width, emulated) {
    const name = `${width} px at ratio ${ratio}, ${emulated ? 'emulated' : 'of the screen'}`;
    const browser = await launch({width: 600, height: HEIGHT, scale: emulated ? 1 : ratio});
    try {
        const page = await browser.page('about:blank', {width, height: HEIGHT});
        await page.call('Emulation.setDeviceMetricsOverride', {width, height: HEIGHT, deviceScaleFactor: emulated ? ratio : 0, mobile: true});
        await page.call('Emulation.setTouchEmulationEnabled', {enabled: true, maxTouchPoints: 1});
        await page.call('Page.navigate', {url: base});
        await page.waitFor(`${STAGE}?.at > 1000 && ${STAGE}.pictures > 0`, 90000);
        const is = await page.evaluate(`(() => { const s = ${STAGE}, g = s.grid(), r = s.el.getBoundingClientRect(), d = document.documentElement;
            return {ratio: devicePixelRatio, wide: r.width * devicePixelRatio, high: r.height * devicePixelRatio, columns: g.columns, unit: g.unit, canvas: [s.canvas.width, s.canvas.height], page: d.scrollWidth, window: innerWidth}; })()`);
        expect(is.ratio === ratio && is.window === width, `${name}: the page is in that window (${is.window} px, ratio ${is.ratio})`);
        expect(is.columns * is.unit <= is.wide && (is.columns + 1) * is.unit > is.wide, `${name}: ${is.columns} columns of ${is.unit} device pixels fill ${is.wide}`);
        expect(Math.abs(is.canvas[0] - is.wide) < 2 && Math.abs(is.canvas[1] - is.high) < 2, `${name}: a pixel drawn is a pixel of the screen (${is.canvas.join(' x ')})`);
        expect(is.page <= is.window, `${name}: the page is no wider than the window`);
        for (const line of [names(is.columns), ...LINES, ...MENU]) {
            const at = await page.waitFor(place(line), 8000).catch(() => null);
            expect(at && at.left >= 0 && at.right <= width, `${name}: "${line}" stands whole`);
        }
        if (pictures) await page.screenshot(join(pictures, `phone-${width}-${ratio}-${emulated ? 'emulated' : 'screen'}.png`));
        // A finger on the right arrow goes through all the ways to draw and comes round, and on the left one goes back; 18 px
        // above an arrow is still the arrow, and neither moves.
        const bar = await page.waitFor(BAR, 8000).catch(() => null), seen = [bar?.is], back = [];
        const touch = async (x, y) => { await page.call('Input.dispatchTouchEvent', {type: 'touchStart', touchPoints: [{x, y}]}); await page.call('Input.dispatchTouchEvent', {type: 'touchEnd', touchPoints: []}); };
        const press = async (side, was) => { await touch(bar[side], bar.y - 18); return page.waitFor(`(() => { const b = ${BAR}; return b && b.is !== '${was}' && b; })()`, 8000).catch(() => null); };
        let still = !!bar;
        for (let i = 0; bar && still && i < DRAWN.length; i++) { const b = await press('right', seen.at(-1)); seen.push(b?.is); still = !!b && b.left === bar.left && b.right === bar.right; }
        for (let i = 0; bar && still && i < 2; i++) { const b = await press('left', back.at(-1) ?? seen.at(-1)); back.push(b?.is); still = !!b; }
        expect(still && seen.join() === [...DRAWN, 'default'].join() && back.join() === 'alpha,braille', `${name}: a finger goes through what all is drawn with (${seen.join(' ')}), and back (${back.join(' ')})`);
        for (let i = 0; bar && still && i < 2; i++) await press('right', ['braille', 'alpha'][i]);
        // The first program of the story, gone to by the page's own keys, is whole in the window and drawn in its size.
        // A key goes one stop on from where the page's last picture was, and the page sets out with the next one. So the key after
        // it waits until the page has arrived and has drawn a picture from there: a page that stands still may not have set out
        // yet, and on a slow machine that is for long.
        await page.evaluate(`window.arrived = 0; addEventListener('scrollend', () => ++window.arrived); document.querySelector('.story canvas').focus({preventScroll: true})`);
        for (let i = 0; i < FIRST; i++) {
            const was = await page.evaluate('window.arrived');
            for (const type of ['rawKeyDown', 'keyUp']) await page.key(type, {key: 'ArrowDown', code: 'ArrowDown', windowsVirtualKeyCode: 40});
            await page.waitFor(`window.arrived > ${was}`, 20000).catch(() => null);
            const drawn = await page.evaluate(`${STAGE}.pictures`);
            await page.waitFor(`${STAGE}.pictures > ${drawn} + 1`, 20000).catch(() => null);
        }
        const exhibit = await page.waitFor(`(() => { const s = ${STAGE}, m = s.middle, g = s.grid(); return m?.running.id === '${story.stops[FIRST].piece}' && m.running.frames > 2 && {left: m.x / g.pixel, right: (m.x + m.running.grid.columns * m.running.grid.width) / g.pixel}; })()`, 60000).catch(() => null);
        expect(exhibit && exhibit.left >= 0 && exhibit.right <= width, `${name}: the program that hangs there is in the window (${exhibit ? `${Math.round(exhibit.left)} to ${Math.round(exhibit.right)} px` : 'it never came'})`);
        if (pictures) await page.screenshot(join(pictures, `phone-${width}-${ratio}-${emulated ? 'emulated' : 'screen'}-program.png`));
        await page.evaluate(`window.scrollTo(0, 0)`);
        // A finger on a word of the menu, at the edge of a place 40 pixels high.
        const docs = await page.waitFor(`scrollY < 1 && ${place('docs')}`, 20000).catch(() => null);
        if (docs) {
            const x = (docs.left + docs.right) / 2, y = docs.y + 18;
            await page.call('Input.dispatchTouchEvent', {type: 'touchStart', touchPoints: [{x, y}]});
            await page.call('Input.dispatchTouchEvent', {type: 'touchEnd', touchPoints: []});
        }
        expect(docs && await page.waitFor(`location.pathname === '/docs/'`, 15000).then(() => true, () => false), `${name}: a finger on "docs", 18 px below the word, opens the documentation`);
    } finally { await browser.close(); }
}

for (const emulated of [false, true]) for (const ratio of ratios) for (const width of [360, 390, 430]) await look(ratio, width, emulated);
server.close();
console.log(failures.length ? `${failures.length} failed` : 'all passed');
process.exit(failures.length ? 1 : 0);

// The end of the front page in headless Chrome, against the built site: its foot is drawn by the program, so at the very end
// nothing but its cells is in the window, they stay where they are however far somebody scrolls on, and each place it names
// opens under a click, a finger and the arrows with Enter.
//   node site/test/front-end.mjs DIST_DIR [--only 360|390|1440] [--pictures DIR]
// Each width can run beside the others; the page without JavaScript goes with the widest. Without --only all of it is run. It serves DIST_DIR itself on a free local port. Exits 1 with the reasons when a check fails.
import {readFileSync, statSync} from 'node:fs';
import {createServer} from 'node:http';
import {extname, join, normalize} from 'node:path';
import {launch} from '../../tools/gallery/chrome.mjs';
import {storyOf} from '../pages.mjs';

const dist = process.argv[2] ?? 'dist-site', pictures = process.argv.indexOf('--pictures') < 0 ? null : process.argv[process.argv.indexOf('--pictures') + 1];
const WIDTHS = [[360, 740, true], [390, 844, true], [1440, 900, false]], only = process.argv.includes('--only') ? process.argv[process.argv.indexOf('--only') + 1] : null;
if (only !== null && !WIDTHS.some(([width]) => String(width) === only)) { console.error(`--only is one of ${WIDTHS.map(([width]) => width).join(', ')}`); process.exit(2); }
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
const expect = (right, what) => { console.log(`${right ? 'ok  ' : 'FAIL'} ${what}`); if (!right) failed++; };

const STAGE = `document.querySelector('.story .stage')?.stage`;
const story = storyOf(readFileSync(new URL('../../apps/front/story.h', import.meta.url), 'utf8'));
const ways = story.ways.filter(way => ['FROM_SITE', 'FROM_BOOKS', 'FROM_SOURCE'].includes(way.from));
// The rows of the window as they are read, and where the last line that has these words stands, in the page's pixels.
const place = what => `(() => { const s = ${STAGE}, t = s?.text, at = s?.grid(), want = [...${JSON.stringify(what)}].map(c => c.codePointAt(0));
    if (!t?.scalars) return null;
    for (let i = t.scalars.length - want.length; i >= t.columns * 3; i--) if (i % t.columns + want.length <= t.columns && want.every((c, k) => t.scalars[i + k] === c))
        return {left: (at.x + i % t.columns * at.unit) / at.pixel, right: (at.x + (i % t.columns + want.length) * at.unit) / at.pixel, y: (Math.floor(i / t.columns) + 0.5) * at.unit * 2 / at.pixel};
    return null; })()`;

for (const [width, height, phone] of WIDTHS.filter(([width]) => only === null || String(width) === only)) {
    const browser = await launch({width: Math.max(width, 600), height, scale: phone ? 3 : 1}), size = `${width} px`;
    try {
        // A page of its own that stands at the end; what a way opens is asked of the program, and the page stays.
        const page = await browser.page('about:blank', {width, height});
        await page.call('Emulation.setDeviceMetricsOverride', {width, height, deviceScaleFactor: phone ? 0 : 1, mobile: phone});
        if (phone) await page.call('Emulation.setTouchEmulationEnabled', {enabled: true, maxTouchPoints: 1});
        await page.call('Page.navigate', {url: base});
        await page.waitFor(`${STAGE}?.at > 1000 && ${STAGE}.pictures > 0`, 90000);
        const end = async () => {
            await page.evaluate(`window.scrollTo(0, document.documentElement.scrollHeight)`);
            return page.waitFor(place(ways[0].label), 15000).then(() => page.waitFor(place(ways.at(-1).label), 15000)).catch(() => null);
        };
        expect(await end(), `${size}: at the end of the page its foot is drawn`);
        await new Promise(r => setTimeout(r, 1500));
        const look = () => page.evaluate(`(() => {
            const s = ${STAGE}, r = s.el.getBoundingClientRect(), foot = document.querySelector('footer.site').getBoundingClientRect(), strangers = [];
            for (let y = 1; y < innerHeight; y += 12) for (let x = 1; x < innerWidth; x += 12) { const e = document.elementFromPoint(x, y); if (!s.el.contains(e) && !e?.contains(s.el)) strangers.push(e?.tagName + '.' + e?.className); }
            return {top: r.top, bottom: r.bottom, window: innerHeight, at: scrollY, most: document.documentElement.scrollHeight - innerHeight, foot: [foot.width, foot.height], strangers: [...new Set(strangers)],
                    under: document.documentElement.scrollHeight - (document.querySelector('.story').getBoundingClientRect().bottom + scrollY)}; })()`);
        const first = await look();
        expect(Math.abs(first.top) < 1 && Math.abs(first.bottom - first.window) < 1 && !first.strangers.length, `${size}: nothing but the program is in the window (${JSON.stringify(first)})`);
        expect(first.under <= 1 && first.foot[0] <= 1 && first.foot[1] <= 1, `${size}: the page ends where the program ends (${first.under} px under it)`);
        if (pictures) await page.screenshot(join(pictures, `front-end-${width}.png`));
        const words = await page.evaluate(place(ways[0].label));
        for (let i = 0; i < 4; i++) await page.call('Input.dispatchMouseEvent', {type: 'mouseWheel', x: width / 2, y: height / 2, deltaX: 0, deltaY: 600});
        await new Promise(r => setTimeout(r, 1200));
        const second = await look(), after = await page.evaluate(place(ways[0].label));
        expect(second.top === first.top && second.at === first.at && after?.y === words?.y && after?.left === words?.left, `${size}: who scrolls on moves nothing (${first.at} and ${second.at} px)`);

        for (const line of ['ARGAND IS BUILT WITH ARGAND', 'Damien Heiser']) {
            const at = await page.evaluate(place(line === 'Damien Heiser' || width < 700 ? line : [...line].join(' ')));
            expect(at && at.left >= 0 && at.right <= width, `${size}: "${line}" stands whole`);
        }
        // Each opens: where the page would go is written down, and it stays for the next.
        await page.evaluate(`(() => { window.went = []; window.open = url => { went.push(String(url)); return null; };
            navigation.addEventListener('navigate', event => { if (event.destination.sameDocument) return; went.push(event.destination.url.replace(${JSON.stringify(base)}, '')); event.preventDefault(); }); })()`);
        const went = async () => { for (let i = 0; i < 40; i++) { const list = await page.evaluate(`window.went.splice(0)`); if (list.length) return list; await new Promise(r => setTimeout(r, 50)); } return []; };
        // The menu over it: each entry is a place of 44 by 44 pixels at least, which a finger may meet anywhere. The sky's
        // blocks stand in the same row and are read as blanks.
        if (phone) for (const word of ['gallery', 'stage', 'docs', 'source']) {
            const at = await page.evaluate(`(() => { const s = ${STAGE}, t = s.text, at = s.grid(), row = String.fromCodePoint(...[...t.scalars.slice(t.columns, 2 * t.columns)].map(c => c > 32 && c < 0x2500 ? c : 32)), i = row.indexOf(' ${word} ') + 1;
                return i && {x: (at.x + (i + ${word.length / 2}) * at.unit) / at.pixel, y: 3 * at.unit / at.pixel, high: at.unit * 2 / at.pixel, cell: at.unit / at.pixel}; })()`);
            if (!at) { expect(false, `${size}: "${word}" stands in the menu`); continue; }
            // The program answers by cells, so a finger on each cell from the middle outward, half a cell at a time at most, misses
            // none; the last stands 21 px from the middle, which makes a place of 44 px and a bit less for a rounded edge.
            const opens = async (x, y) => { await page.call('Input.dispatchTouchEvent', {type: 'touchStart', touchPoints: [{x, y}]}); await page.call('Input.dispatchTouchEvent', {type: 'touchEnd', touchPoints: []});
                await new Promise(r => setTimeout(r, 40)); return (await page.evaluate(`window.went.splice(0)`)).some(url => url.includes(word === 'source' ? 'github.com' : word)); };
            const steps = Math.ceil(21 / (at.cell / 2)), silent = [];
            for (const [name, dx, dy] of [['left', -1, 0], ['right', 1, 0], ['up', 0, -1], ['down', 0, 1]])
                for (let i = name === 'left' ? 0 : 1; i <= steps; i++) { const far = 21 * i / steps; if (!await opens(at.x + dx * far, at.y + dy * far)) silent.push(`${far.toFixed(1)} px ${name}`); }
            expect(!silent.length, `${size}: "${word}" of the menu opens under a finger everywhere within 21 px of its middle (${silent.join(', ') || `asked at ${4 * steps + 1} places`})`);
        }
        for (const way of ways) {
            const at = await page.evaluate(place(way.label));
            if (!at) { expect(false, `${size}: "${way.label}" is drawn`); continue; }
            const x = (at.left + at.right) / 2, y = at.y;
            if (phone) { await page.call('Input.dispatchTouchEvent', {type: 'touchStart', touchPoints: [{x, y}]}); await page.call('Input.dispatchTouchEvent', {type: 'touchEnd', touchPoints: []}); }
            else for (const type of ['mouseMoved', 'mousePressed', 'mouseReleased']) await page.call('Input.dispatchMouseEvent', {type, x, y, button: type === 'mouseMoved' ? 'none' : 'left', buttons: type === 'mousePressed' ? 1 : 0, clickCount: type === 'mouseMoved' ? 0 : 1});
            const to = await went();
            expect(to.length === 1 && to[0] === way.url, `${size}: ${phone ? 'a finger' : 'a click'} on "${way.label}" opens ${way.url} (${to})`);
        }
        await page.evaluate(`document.querySelector('.story canvas').focus({preventScroll: true})`);
        const press = async (key, code) => { for (const type of ['rawKeyDown', 'keyUp']) await page.key(type, {key, code: key, windowsVirtualKeyCode: code}); await new Promise(r => setTimeout(r, 60)); };
        const reached = [];
        for (const way of ways) { await press('ArrowRight', 39); await press('Enter', 13); reached.push(...await went()); }
        expect(reached.join() === ways.map(way => way.url).join(), `${size}: the arrows and Enter open each in its turn (${reached.length} of ${ways.length})`);
        await press('ArrowLeft', 37); await press('Enter', 13);
        const back = await went();
        expect(back.join() === ways.at(-2).url, `${size}: and the left arrow goes back (${back})`);
        // Who comes with the keyboard finds the page's own link, and sees it.
        const focused = await page.evaluate(`(() => { const a = document.querySelector('footer.site a'); a.focus({preventScroll: true}); const r = a.getBoundingClientRect(), s = getComputedStyle(a); const is = {seen: s.visibility, w: r.width, h: r.height, inside: r.bottom <= innerHeight && r.left >= 0}; a.blur(); return is; })()`);
        expect(focused.seen === 'visible' && focused.w > 20 && focused.h > 12 && focused.inside, `${size}: a link of the page's own footer is seen while the keyboard is on it (${JSON.stringify(focused)})`);
    } finally { await browser.close(); }
}
if (only === null || only === '1440') {   // And without JavaScript the footer is the page's own.
    const browser = await launch({width: 1440, height: 900, scale: 1});
    try {
        const page = await browser.page('about:blank', {width: 1440, height: 900});
        await page.call('Emulation.setScriptExecutionDisabled', {value: true});
        await page.call('Page.navigate', {url: base});
        await new Promise(r => setTimeout(r, 1500));
        const {root} = await page.call('DOM.getDocument', {depth: 1}), {nodeId} = await page.call('DOM.querySelector', {nodeId: root.nodeId, selector: 'footer.site'});
        const {model} = await page.call('DOM.getBoxModel', {nodeId});
        expect(model.width > 400 && model.height > 40, `without JavaScript the page has its footer (${model.width} x ${model.height} px)`);
    } finally { await browser.close(); }
}
server.close();
console.log(failed ? `the end of the front page: ${failed} failed` : 'the end of the front page: all right');
process.exit(failed ? 1 : 0);

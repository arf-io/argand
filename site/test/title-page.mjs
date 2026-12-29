// The title of the front page can be read, in headless Chrome against the built site: every letter of the lines under the
// word stands at least 4.5 to 1 against the picture behind it (WCAG 2, 1.4.3), in windows from a telephone's to a wide
// desk's. And the sun stays the sun: no letter stands before it, and when the lines are there its middle is as bright as it
// was before they came, to four fifths at least.
//   node site/test/title-page.mjs DIST_DIR [--pictures DIR]
// It serves DIST_DIR itself on a free local port. Exits 1 with the reasons when a check fails.
import {readFileSync, statSync, writeFileSync} from 'node:fs';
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
const failures = [];
const expect = (condition, message) => { console.log(`${condition ? 'ok  ' : 'FAIL'} ${message}`); if (!condition) failures.push(message); };

const STAGE = `document.querySelector('.story .stage')?.stage`, LEAST = 4.5, LOOKS = 6;
// Each line of the title as it is written in a wide window or in a narrow one.
const LINES = [/(Interfaces, charts, 3D and shaders|Graphics) in terminal characters/, /(In a terminal, over SSH, in a window, in a|Terminal, SSH, window,) web page/,
               /C\W+Rust\W+Go\W+Python\W+TypeScript/, /A R G A N D   I S   B U I L T   W I T H   A R G A N D|ARGAND IS BUILT WITH ARGAND/, /It's fun, seriously\. It's seriously fun\./];
// Every row of the window as its letters read, without the characters that the sky is drawn with, and where its cells stand
// in the page's pixels.
const ROWS = `(() => { const s = ${STAGE}, t = s?.text, at = s?.grid(); if (!t?.scalars) return null;
    return {x: at.x, y: at.y, unit: at.unit, rows: Array.from({length: t.scalars.length / t.columns}, (_, y) =>
        [...t.scalars.slice(y * t.columns, (y + 1) * t.columns)].map(c => c <= 32 || c >= 0x2500 ? ' ' : String.fromCodePoint(c)).join(''))}; })()`;
const find = ({x, y, unit, rows}, line) => { for (const [row, said] of rows.entries()) { const m = line.exec(said); if (m) return {said: m[0], cells: [...m[0]].flatMap((c, i) =>
    c === ' ' ? [] : [[x + (m.index + i) * unit, y + row * unit * 2, unit, unit * 2]])}; } };
// In a page of its own: how far each of those places' letters stands from what is behind it. The middle of all points of a
// cell is what is behind, for a stroke covers less than half. The letters of a line have one colour, and WCAG 2 compares that
// colour, not what a system's smoothing leaves of it in a small point. So it is what half of the line's letters reach.
const CONTRAST = (png, cells) => `(async () => {
    const image = await createImageBitmap(await (await fetch('data:image/png;base64,${png}')).blob()), c = new OffscreenCanvas(image.width, image.height).getContext('2d');
    c.drawImage(image, 0, 0);
    const part = v => (v /= 255) <= 0.04045 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4;
    return ${JSON.stringify(cells)}.map(([x, y, w, h]) => { const d = c.getImageData(Math.round(x), Math.round(y), Math.round(w), Math.round(h)).data, light = [];
        for (let i = 0; i < d.length; i += 4) light.push(0.2126 * part(d[i]) + 0.7152 * part(d[i + 1]) + 0.0722 * part(d[i + 2]));
        light.sort((a, b) => a - b);
        return [light.at(-1), light[light.length >> 1]]; }); })()`;
const contrasts = each => { const letter = each.map(([bright]) => bright).sort((a, b) => a - b)[each.length >> 1]; return each.map(([, behind]) => (letter + 0.05) / (behind + 0.05)); };

// In a page of its own: the sun between two rows of points, the one thing there that is as light and as orange as that. The
// lanterns are too, but few points are theirs, so what lies far out counts for nothing.
const SUN = (png, top, bottom) => `(async () => {
    const image = await createImageBitmap(await (await fetch('data:image/png;base64,${png}')).blob()), c = new OffscreenCanvas(image.width, image.height).getContext('2d');
    c.drawImage(image, 0, 0);
    const top = ${Math.round(top)}, d = c.getImageData(0, top, image.width, ${Math.round(bottom - top)}).data, xs = [], ys = [];
    for (let i = 0; i < d.length; i += 4) if (d[i] > 215 && d[i + 1] > 95 && d[i + 2] < 0.62 * d[i]) { xs.push(i / 4 % image.width); ys.push(top + Math.floor(i / 4 / image.width)); }
    if (xs.length < 400) return null;
    xs.sort((a, b) => a - b); ys.sort((a, b) => a - b);
    const at = (all, part) => all[Math.floor(part * (all.length - 1))], radius = (at(xs, 0.98) - at(xs, 0.02)) / 2;
    // Its lower part may be behind the sand: its middle is as far under its upper edge as it is wide to a side.
    return {x: (at(xs, 0.98) + at(xs, 0.02)) / 2, y: at(ys, 0.5), radius, middle: at(ys, 0.02) + radius}; })()`;
// How light the picture is on average around the middle of what is seen of it.
const LIGHT = (png, {x, y, radius}) => `(async () => {
    const image = await createImageBitmap(await (await fetch('data:image/png;base64,${png}')).blob()), c = new OffscreenCanvas(image.width, image.height).getContext('2d');
    c.drawImage(image, 0, 0);
    const r = ${Math.max(6, Math.round(radius * 0.4))}, d = c.getImageData(${Math.round(x)} - r, ${Math.round(y)} - r, 2 * r, 2 * r).data;
    let sum = 0;
    for (let i = 0; i < d.length; i += 4) sum += 0.2126 * d[i] + 0.7152 * d[i + 1] + 0.0722 * d[i + 2];
    return sum / (d.length / 4); })()`;

// The page before its lines have come, which is for less than two seconds: a slow browser is past them before it has made a
// picture of the page. So the page's own pictures stop at the first after HELD milliseconds until window.letGo(). Until then
// its clock goes on by no more than STEP from one picture to the next: where one takes two seconds, it would go past all of it.
const HELD = 600, STEP = 100, HOLD = `{
    const ask = window.requestAnimationFrame.bind(window), forget = window.cancelAnimationFrame.bind(window), held = new Map();
    let free = false, real = null, told = 0;
    const clock = at => { if (at !== real) { told = free || real === null ? at : told + Math.min(at - real, ${STEP}); real = at; } return told; };
    window.requestAnimationFrame = f => { const id = ask(at => { if (free || !(${STAGE}?.at > ${HELD})) f(clock(at)); else held.set(id, f); }); return id; };
    window.cancelAnimationFrame = id => { held.delete(id); forget(id); };
    window.holds = () => held.size > 0;
    window.letGo = () => { free = true; for (const f of held.values()) ask(f); held.clear(); };
}`;
async function before(page) {
    await page.call('Page.addScriptToEvaluateOnNewDocument', {source: HOLD});
    for (let tries = 0; tries < 6; ++tries) {
        await page.call('Page.navigate', {url: 'about:blank'});
        await page.call('Page.navigate', {url: `http://127.0.0.1:${server.address().port}/`});
        await page.waitFor(`window.holds?.() && ${STAGE}?.pictures > 0`, 90000);
        const {data} = await page.call('Page.captureScreenshot', {format: 'png'}), rows = await page.evaluate(ROWS);
        await page.evaluate('window.letGo()');
        if (rows && !LINES.some(line => find(rows, line))) return data;
    }
    return null;
}

async function look(width, height, ratio) {
    const name = `${width} by ${height} at ratio ${ratio}`, browser = await launch({width: Math.max(600, width), height, scale: ratio});
    try {
        const eye = await browser.page('about:blank', {width: 300, height: 200}), page = await browser.page('about:blank', {width, height});
        await page.call('Emulation.setDeviceMetricsOverride', {width, height, deviceScaleFactor: 0, mobile: width < 600});
        const bare = await before(page);
        expect(bare, `${name}: a picture from before the lines come`);
        await page.waitFor(`${STAGE}?.at > 6000 && ${STAGE}.pictures > 0`, 90000);      // the lines are all there after three seconds
        const rows = await page.evaluate(ROWS), {data} = await page.call('Page.captureScreenshot', {format: 'png'});
        // The stars twinkle and the lanterns go by: a letter has to be read at every moment, so there is more than one look.
        const looks = [data];
        while (looks.length < LOOKS) { await new Promise(done => setTimeout(done, 400)); looks.push((await page.call('Page.captureScreenshot', {format: 'png'})).data); }
        if (pictures) writeFileSync(join(pictures, `title-${width}x${height}@${ratio}.png`), Buffer.from(data, 'base64'));
        const lines = LINES.map(line => find(rows, line));
        expect(lines.slice(0, 4).every(Boolean), `${name}: the lines are there (${lines.filter(Boolean).length})`);
        for (const line of lines.filter(Boolean)) {
            let least = Infinity;
            for (const look of looks) least = Math.min(least, ...contrasts(await eye.evaluate(CONTRAST(look, line.cells))));
            expect(least >= LEAST, `${name}: "${line.said}" stands ${least.toFixed(1)} to 1 against what is behind it, at least`);
        }
        const cells = lines.filter(Boolean).flatMap(line => line.cells), first = Math.min(...cells.map(([, y]) => y)), sun = bare && await eye.evaluate(SUN(bare, first - rows.unit, height * ratio * 0.68));
        expect(sun, `${name}: the sun is there`);
        if (!sun) return;
        const near = Math.min(...cells.map(([x, y, w, h]) => Math.hypot(x + w / 2 - sun.x, y + h / 2 - sun.middle))) / sun.radius;
        expect(near > 1, `${name}: no letter stands before the sun (the nearest is ${near.toFixed(2)} of its radius from its middle)`);
        const was = await eye.evaluate(LIGHT(bare, sun)), is = await eye.evaluate(LIGHT(data, sun));
        expect(is >= 0.8 * was, `${name}: the sun's middle keeps ${(is / was * 100).toFixed(0)} % of its light when the lines are there`);
    } finally { await browser.close(); }
}

for (const [width, height, ratio] of [[1440, 900, 1], [1440, 900, 2], [1920, 1080, 1], [1100, 700, 1], [1024, 768, 1], [768, 1024, 1], [2560, 1440, 1], [390, 844, 3], [360, 740, 2]]) await look(width, height, ratio);
server.close();
console.log(failures.length ? `${failures.length} failed` : 'all passed');
process.exit(failures.length ? 1 : 0);

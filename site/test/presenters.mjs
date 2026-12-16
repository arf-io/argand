// The two browser presenters, the GPU's (WebGL2) and the 2D canvas's, must show a frame alike: for every cell, the
// mean colour of its pixels in one may differ from the other's by little more than antialiasing. Runs headless Chrome
// on the presenter's own modules (gallery/web), so it needs no build.
//   node site/test/presenters.mjs [--tolerance 24]
// Exits 1 when a cell differs by more than the tolerance (out of 255, the largest of the three channels' means), or
// when the GPU presenter could not be made. CHROME names the browser, as for tools/gallery/chrome.mjs.
import {createServer} from 'node:http';
import {readFileSync} from 'node:fs';
import {dirname, join} from 'node:path';
import {fileURLToPath} from 'node:url';
import {launch} from '../../tools/gallery/chrome.mjs';

const argv = process.argv.slice(2);
const tolerance = Number(argv[argv.indexOf('--tolerance') + 1] || 0) || 24;
const web = join(dirname(fileURLToPath(import.meta.url)), '..', '..', 'gallery', 'web');

const PAGE = `<!doctype html><meta charset="utf-8"><body style="margin:0;background:#000">
<canvas id="gpu"></canvas><canvas id="flat"></canvas>
<script type="module">
import {CellCanvas} from './canvas.mjs';
const columns = 24, rows = 5, cells = new Uint32Array(columns * rows * 4), clusters = new Map();
const kinds = [];
const put = (x, y, text, {fg = 0xe8e4d8, bg = 0x101820, columns: wide = 1, kind = 'text'} = {}) => {
    const i = y * columns + x, scalar = text.codePointAt(0), cluster = [...text].length > 1;
    cells.set([scalar, fg, bg, 1 | (cluster ? 4 : 0) | (wide << 8)], i * 4);
    if (cluster) clusters.set(i, text);
    kinds[i] = kind;
    for (let k = 1; k < wide; k++) { cells.set([32, fg, bg, 2 | (wide << 8)], (i + k) * 4); kinds[i + k] = kind; }
};
for (let i = 0; i < columns * rows; i++) { cells.set([32, 0xe8e4d8, 0x101820 + (i % 7) * 0x030303, 0], i * 4); kinds[i] = 'space'; }
[...'Argand cells'.padEnd(14, '.')].forEach((ch, x) => put(x, 0, ch, {fg: 0xffd27a}));
put(0, 1, '界', {columns: 2, kind: 'wide'}); put(2, 1, '語', {columns: 2, fg: 0x7ad0ff, kind: 'wide'});
[...'⠀⣿⡇⢸'].forEach((ch, x) => put(5 + x, 1, ch, {fg: 0x9effa0, kind: 'braille'}));
[...'░▒▓█▀▄'].forEach((ch, x) => put(10 + x, 1, ch, {fg: 0xff8ab0, bg: 0x202040, kind: 'block'}));
[...'┌─┐│└┘'].forEach((ch, x) => put(x, 2, ch, {fg: 0xc0c0c0, kind: 'box'}));
put(8, 2, 'é', {kind: 'cluster'}); put(10, 2, 'ä', {fg: 0x40ff40, kind: 'cluster'});
put(12, 2, '\u{1F319}', {columns: 2, kind: 'emoji'}); put(15, 2, '\u{1F3B5}', {columns: 2, bg: 0x302010, kind: 'emoji'});
[...'Aa Zz 09 #@'].forEach((ch, x) => put(x, 3, ch, {fg: 0x101010, bg: 0xf0f0e0}));
[...'fg on bg'].forEach((ch, x) => put(x, 4, ch, {fg: 0x00ffff, bg: 0x800000}));
const frame = {columns, rows, cells, clusters};
const gpu = new CellCanvas(document.getElementById('gpu'), {cellWidth: 10});
const flat = new CellCanvas(document.getElementById('flat'), {cellWidth: 10, renderer: '2d'});
gpu.draw(frame); flat.draw(frame);
const read = canvas => {
    const copy = document.createElement('canvas');
    copy.width = canvas.width; copy.height = canvas.height;
    const ctx = copy.getContext('2d');
    ctx.drawImage(canvas, 0, 0);
    return ctx.getImageData(0, 0, copy.width, copy.height);
};
const a = read(gpu.canvas), b = read(flat.canvas);
const w = gpu.w, h = gpu.h, report = [];
for (let y = 0; y < rows; y++) for (let x = 0; x < columns; x++) {
    const sums = [0, 0, 0, 0, 0, 0];
    for (let py = y * h; py < (y + 1) * h; py++) for (let px = x * w; px < (x + 1) * w; px++) {
        const o = (py * a.width + px) * 4;
        for (let c = 0; c < 3; c++) { sums[c] += a.data[o + c]; sums[3 + c] += b.data[o + c]; }
    }
    const n = w * h, worst = Math.max(...[0, 1, 2].map(c => Math.abs(sums[c] - sums[3 + c]) / n));
    report.push({x, y, kind: kinds[y * columns + x], worst});
}
window.result = {painter: gpu.constructor.name, other: flat.constructor.name, size: [a.width, a.height, b.width, b.height], report};
document.body.dataset.ready = '1';
</script>`;

const types = {'.mjs': 'text/javascript'};
const server = createServer((request, response) => {
    const path = new URL(request.url, 'http://local').pathname;
    if (path === '/') { response.writeHead(200, {'content-type': 'text/html'}); response.end(PAGE); return; }
    const name = path.slice(1);
    if (!/^[a-z0-9-]+\.mjs$/.test(name)) { response.writeHead(404); response.end(); return; }
    try { response.writeHead(200, {'content-type': types['.mjs']}); response.end(readFileSync(join(web, name))); }
    catch { response.writeHead(404); response.end(); }
});
await new Promise(done => server.listen(0, '127.0.0.1', done));
const browser = await launch({width: 800, height: 400, scale: 1});
let failed = false;
try {
    // A page starts empty; goto loads the comparison and waits until it has said it is done.
    const page = await browser.page('about:blank');
    await page.goto(`http://127.0.0.1:${server.address().port}/`);
    const result = await page.evaluate('window.result');
    console.log(`${result.painter} against ${result.other}, canvases ${result.size.join(' by ')}, tolerance ${tolerance}`);
    if (result.painter !== 'WebGLCells') { console.log('the GPU presenter was not made'); failed = true; }
    const byKind = new Map();
    for (const cell of result.report) {
        const k = byKind.get(cell.kind) ?? {cells: 0, worst: 0, at: null};
        k.cells++;
        if (cell.worst > k.worst) { k.worst = cell.worst; k.at = `${cell.x},${cell.y}`; }
        byKind.set(cell.kind, k);
    }
    for (const [kind, k] of byKind) {
        const over = k.worst > tolerance;
        failed ||= over;
        console.log(`  ${kind.padEnd(8)} ${String(k.cells).padStart(3)} cells, largest difference ${k.worst.toFixed(1)}${k.at ? ` at ${k.at}` : ''}${over ? '  OVER' : ''}`);
    }
} finally {
    await browser.close();
    server.close();
}
process.exit(failed ? 1 : 0);

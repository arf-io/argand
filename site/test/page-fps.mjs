// The frames a second each page shows in headless Chrome, and what one frame costs its program and its canvas.
//
//   node site/test/page-fps.mjs DIST-SITE [--seconds 6] [--width 1600] [--height 1000] [--scale 1] [--query ?renderer=2d]
//
// DIST-SITE is a built site, served here on a loopback port. For each page every stage on screen is counted: the
// frames it drew in the given seconds, and the page's own smoothed milliseconds per frame for the program and for
// the canvas (Stage.cost). CHROME names the browser binary if it is not found by itself. Reports; judges nothing.
import {statSync, readFileSync} from 'node:fs';
import {createServer} from 'node:http';
import {extname, join, normalize, resolve} from 'node:path';
import {launch} from '../../tools/gallery/chrome.mjs';

const argv = process.argv.slice(2);
const option = (name, fallback) => { const i = argv.indexOf('--' + name); return i < 0 ? fallback : argv[i + 1]; };
const dist = resolve(argv[0] ?? 'dist-site');
const SECONDS = Number(option('seconds', 6));
const width = Number(option('width', 1600)), height = Number(option('height', 1000)), scale = Number(option('scale', 1));
const pages = (option('pages', null)?.split(',')) ?? ['', 'gallery/', 'gallery/#orrery', 'gallery/#signal', 'studio/'];
const query = option('query', '');                     // added to every page's address, as ?renderer=2d

const types = {'.html': 'text/html', '.mjs': 'text/javascript', '.js': 'text/javascript', '.css': 'text/css', '.wasm': 'application/wasm',
               '.json': 'application/json', '.svg': 'image/svg+xml', '.png': 'image/png', '.woff2': 'font/woff2'};
const server = createServer((request, response) => {
    let file = join(dist, normalize(decodeURIComponent(new URL(request.url, 'http://local').pathname)).replace(/^(\.\.[\/\\])+/, ''));
    try {
        if (statSync(file).isDirectory()) file = join(file, 'index.html');
        const body = readFileSync(file);
        response.writeHead(200, {'content-type': types[extname(file)] ?? 'application/octet-stream'});
        response.end(body);
    } catch {
        response.writeHead(404); response.end();
    }
});
await new Promise(done => server.listen(0, '127.0.0.1', done));
const base = `http://127.0.0.1:${server.address().port}/`;
const wait = ms => new Promise(done => setTimeout(done, ms));

const browser = await launch({width, height, scale});
console.log(`${width} by ${height} CSS pixels at ${scale} device pixels each, ${SECONDS} s a page`);
try {
    for (const path of pages) {
        const page = await browser.page('about:blank', {width, height});
        try {
            const [where, hash = ''] = path.split('#');
            await page.call('Page.navigate', {url: base + where + query + (hash ? '#' + hash : '')});
            await page.waitFor(`[...document.querySelectorAll('.stage')].some(el => el.dataset.state === 'running')`, 60000);
            await wait(2500);
            const seen = JSON.parse(await page.evaluate(`(async () => {
                const stages = [...document.querySelectorAll('.stage')].filter(el => el.stage && el.dataset.state === 'running');
                const counts = stages.map(() => 0);
                stages.forEach((el, i) => { const cells = el.stage.cells, draw = cells.draw.bind(cells); cells.draw = frame => { counts[i]++; return draw(frame); }; });
                const start = performance.now();
                await new Promise(done => setTimeout(done, ${SECONDS * 1000}));
                const seconds = (performance.now() - start) / 1000;
                return JSON.stringify(stages.map((el, i) => { const grid = el.stage.grid();
                    return {app: el.dataset.app, grid: grid.columns + ' by ' + grid.rows, fps: counts[i] / seconds, painter: el.stage.cells.constructor.name,
                            program: el.stage.cost[0], canvas: el.stage.cost[1]}; }).filter(s => s.fps > 0));
            })()`));
            console.log(`/${path}`);
            for (const s of seen)
                console.log(`  ${s.app.padEnd(8)} ${s.grid.padEnd(11)} ${s.painter.padEnd(14)} ${s.fps.toFixed(1).padStart(5)} frames a second; ` +
                            `a frame costs the program ${s.program.toFixed(1)} ms and the canvas ${s.canvas.toFixed(1)} ms`);
            const errors = page.logs.filter(line => /^(exception|error)/.test(line));
            if (errors.length) console.log(`  page errors: ${errors.slice(0, 3).join(' | ')}`);
        } catch (error) {
            console.log(`/${path}: ${String(error.message).slice(0, 200)}`);
        } finally {
            await page.close().catch(() => {});
        }
    }
} finally {
    await browser.close();
    server.close();
}

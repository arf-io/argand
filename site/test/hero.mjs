// The top of the front page: what it costs to open, what one picture of it costs, and how it looks.
//
//   node site/test/hero.mjs DIST-SITE OUT-DIR [--only open,cost,pictures] [--shots 1440x900@2,...] [--seconds 4]
//
// DIST-SITE is a built site, served here on a loopback port with gzip, as a web host serves it.
//   open       the files the browser asked for up to the first picture, with their bytes, and when that picture
//              stood, over an emulated connection of 10 Mbit/s with 40 ms to the server
//   cost       for one running second after another: pictures drawn, WebGL draw calls and bytes sent to the GPU
//   pictures   the window at several sizes and pixel ratios, with a piece of the word and of the text cut out at one
//              picture pixel to one device pixel; also while the word is being drawn, and with less motion asked for
// Reports, and fails only when a page logs an error or its first picture never comes. The frame rate of a browser
// without a graphics card says nothing about one that has it, so none is given. CHROME names the browser.
import {mkdirSync, readFileSync, statSync} from 'node:fs';
import {createServer} from 'node:http';
import {extname, join, normalize, resolve} from 'node:path';
import {gzipSync} from 'node:zlib';
import {writeFileSync} from 'node:fs';
import {launch} from '../../tools/gallery/chrome.mjs';

const argv = process.argv.slice(2);
const option = (name, fallback) => { const i = argv.indexOf('--' + name); return i < 0 ? fallback : argv[i + 1]; };
const dist = resolve(argv[0] ?? 'dist-site'), out = resolve(argv[1] ?? 'hero');
const only = option('only', 'open,cost,pictures').split(',');
const SECONDS = Number(option('seconds', 4));
const SHOTS = option('shots', '1280x800@1,1440x900@1,2560x1440@1,390x844@1,1440x900@1.25,1440x900@1.5,1280x800@2,1440x900@2,2560x1440@2,390x844@2,390x844@3')
    .split(',').map(s => { const [size, scale] = s.split('@'), [width, height] = size.split('x').map(Number); return {width, height, scale: Number(scale)}; });
mkdirSync(out, {recursive: true});

const types = {'.html': 'text/html', '.mjs': 'text/javascript', '.js': 'text/javascript', '.css': 'text/css', '.wasm': 'application/wasm',
               '.json': 'application/json', '.svg': 'image/svg+xml', '.png': 'image/png', '.woff2': 'font/woff2'};
const packed = new Map();                              // file -> its bytes as sent
const server = createServer((request, response) => {
    let file = join(dist, normalize(decodeURIComponent(new URL(request.url, 'http://local').pathname)).replace(/^(\.\.[\/\\])+/, ''));
    try {
        if (statSync(file).isDirectory()) file = join(file, 'index.html');
        if (!packed.has(file)) packed.set(file, extname(file) === '.png' ? readFileSync(file) : gzipSync(readFileSync(file)));
        response.writeHead(200, {'content-type': types[extname(file)] ?? 'application/octet-stream', 'cache-control': 'max-age=600',
                                 ...(extname(file) === '.png' ? {} : {'content-encoding': 'gzip'})});
        response.end(packed.get(file));
    } catch {
        response.writeHead(404); response.end();
    }
});
await new Promise(done => server.listen(0, '127.0.0.1', done));
const base = `http://127.0.0.1:${server.address().port}/`;
const wait = ms => new Promise(done => setTimeout(done, ms));
const problems = [];
const complain = (name, page) => {
    const bad = page.logs.filter(line => /^(exception|error)/.test(line));
    if (bad.length) { problems.push(`${name}: ${bad.slice(0, 3).join(' | ')}`); console.log(`  PROBLEMS ${bad.slice(0, 3).join(' | ')}`); }
};

// Runs in the page before anything of its own: counts WebGL's draw calls and the bytes handed to it, and notes when
// the front's stage first stood.
const COUNT = `(() => {
    const n = window.__gpu = {draws: 0, bytes: 0, frames: 0, first: null, exhibit: null};
    const size = (type, format) => {
        const G = WebGL2RenderingContext, parts = {[G.RGBA]: 4, [G.RGBA_INTEGER]: 4, [G.RG]: 2, [G.RG_INTEGER]: 2, [G.RED]: 1, [G.RED_INTEGER]: 1, [G.RGB]: 3}[format] ?? 4;
        return parts * ({[G.UNSIGNED_INT]: 4, [G.FLOAT]: 4, [G.HALF_FLOAT]: 2, [G.UNSIGNED_SHORT]: 2}[type] ?? 1);
    };
    const P = window.WebGL2RenderingContext?.prototype;
    if (P) {
        for (const name of ['drawArrays', 'drawElements', 'drawArraysInstanced', 'drawElementsInstanced']) {
            const call = P[name]; P[name] = function (...a) { n.draws++; return call.apply(this, a); };
        }
        const sub = P.texSubImage2D;
        P.texSubImage2D = function (...a) { if (a.length >= 9) n.bytes += a[4] * a[5] * size(a[7], a[6]); else n.bytes += (a[6]?.width ?? 0) * (a[6]?.height ?? 0) * 4; return sub.apply(this, a); };
        const image = P.texImage2D;
        P.texImage2D = function (...a) { if (a.length >= 9 && a[8]) n.bytes += a[3] * a[4] * size(a[7], a[6]); return image.apply(this, a); };
        for (const name of ['bufferData', 'bufferSubData']) {
            const call = P[name]; P[name] = function (...a) { const d = name === 'bufferData' ? a[1] : a[2]; n.bytes += d?.byteLength ?? 0; return call.apply(this, a); };
        }
    }
    const look = () => {
        n.frames++;
        if (n.first === null && document.querySelector('.hero .stage')?.dataset.state === 'running') requestAnimationFrame(() => { n.first ??= performance.now(); });
        if (n.exhibit === null && [...(document.querySelector('.hero .stage')?.stage?.slots?.values() ?? [])].some(r => r.frames)) n.exhibit = performance.now();
        requestAnimationFrame(look);
    };
    requestAnimationFrame(look);
})()`;

async function open(browser, {width, height, query = '', reduced = false, script = true, slow = false}) {
    const page = await browser.page('about:blank', {width, height});
    await page.call('Page.addScriptToEvaluateOnNewDocument', {source: COUNT});
    if (reduced) await page.call('Emulation.setEmulatedMedia', {features: [{name: 'prefers-reduced-motion', value: 'reduce'}]});
    if (!script) await page.call('Emulation.setScriptExecutionDisabled', {value: true});
    if (slow) await page.call('Network.enable');
    if (slow) await page.call('Network.emulateNetworkConditions', {offline: false, latency: 40, downloadThroughput: 10e6 / 8, uploadThroughput: 5e6 / 8});
    await page.call('Page.navigate', {url: base + query});
    if (script && await page.waitFor(`document.querySelector('.hero .stage')?.dataset.state === 'failed' ? 'failed' : window.__gpu?.first`, 60000) === 'failed')
        throw new Error(`the front did not start: ${page.logs.slice(0, 5).join(' | ')}`);
    return page;
}
const painter = page => page.evaluate(`(() => { const s = document.querySelector('.hero .stage')?.stage; const c = document.querySelector('.hero canvas');
    return JSON.stringify({painter: s?.cells?.constructor.name ?? s?.painter ?? 'none', canvas: c ? [c.width, c.height] : null, dpr: devicePixelRatio,
                           grids: s?.describe?.() ?? (s ? [s.grid()] : [])}); })()`);

// Until the front's own clock has come so far, and how that clock has kept to the time that passed meanwhile.
async function until(page, ms) {
    await page.waitFor(`(() => { const s = document.querySelector('.hero .stage')?.stage; return s && (s.at === undefined ? performance.now() - window.__gpu.first > ${ms} : s.at > ${ms}); })()`, 120000);
    const [own, passed, pictures] = await page.evaluate(`(() => { const s = document.querySelector('.hero .stage').stage; return [s.at ?? 0, performance.now() - window.__gpu.first, s.pictures ?? 0]; })()`);
    console.log(`  the program's clock is at ${Math.round(own)} ms, ${Math.round(passed)} ms after the first picture, with ${pictures} pictures`);
}

async function picture(page, name, clip) {
    const {data} = await page.call('Page.captureScreenshot', clip ? {format: 'png', clip: {...clip, scale: 1}} : {format: 'jpeg', quality: 90});
    writeFileSync(join(out, `${name}.${clip ? 'png' : 'jpg'}`), Buffer.from(data, 'base64'));
}

if (only.includes('open')) {
    const browser = await launch({width: 1440, height: 900, scale: 1});
    try {
        for (const [label, options] of [['an unhurried connection', {}], ['10 Mbit/s, 40 ms', {slow: true}]]) {
            const page = await open(browser, {width: 1440, height: 900, ...options});
            const first = await page.evaluate('window.__gpu.first');
            const asked = JSON.parse(await page.evaluate(`JSON.stringify([{name: location.href, responseEnd: performance.getEntriesByType('navigation')[0].responseEnd},
                ...performance.getEntriesByType('resource').map(r => ({name: r.name, responseEnd: r.responseEnd}))])`));
            console.log(`first picture over ${label}: ${Math.round(first)} ms after the page was asked for`);
            let raw = 0, sent = 0;
            for (const {name, responseEnd} of asked) {
                if (!name.startsWith(base) || !responseEnd || responseEnd > first) continue;
                let file = join(dist, decodeURIComponent(new URL(name).pathname));
                if (statSync(file).isDirectory()) file = join(file, 'index.html');
                const bytes = statSync(file).size, gz = gzipSync(readFileSync(file)).length;
                raw += bytes; sent += gz;
                console.log(`  ${String(bytes).padStart(9)} bytes, ${String(gz).padStart(8)} sent  ${file.slice(dist.length + 1)}`);
            }
            console.log(`  ${String(raw).padStart(9)} bytes, ${String(sent).padStart(8)} sent  in all`);
            const exhibit = await page.waitFor('window.__gpu.exhibit', 30000).catch(() => null);
            if (exhibit) console.log(`  the first exhibit's first picture: ${Math.round(exhibit)} ms after the page was asked for`);
            complain(`open (${label})`, page);
            await page.close();
        }
    } finally { await browser.close(); }
}

if (only.includes('cost')) {
    const browser = await launch({width: 1440, height: 900, scale: 1});
    try {
        for (const reduced of [false, true]) {
            const page = await open(browser, {width: 1440, height: 900, reduced});
            console.log(`what a picture costs at 1440 by 900${reduced ? ', less motion asked for' : ''}: ${await painter(page)}`);
            await wait(6000);
            for (let i = 0; i < SECONDS; i++) {
                const [draws, bytes, frames, cost] = JSON.parse(await page.evaluate(`(async () => { const g = window.__gpu, a = [g.draws, g.bytes, g.frames];
                    await new Promise(done => setTimeout(done, 1000)); const s = document.querySelector('.hero .stage').stage;
                    return JSON.stringify([g.draws - a[0], g.bytes - a[1], g.frames - a[2], s?.cost ?? null]); })()`));
                console.log(`  ${frames} pictures offered by the display, ${draws} draw calls, ${bytes} bytes to the GPU` +
                            `${frames ? `: ${(draws / frames).toFixed(1)} calls and ${Math.round(bytes / frames)} bytes a picture` : ''}; ` +
                            `the page's own milliseconds a picture: ${JSON.stringify(cost)}`);
            }
            complain('cost', page);
            await page.close();
        }
    } finally { await browser.close(); }
}

if (only.includes('pictures')) {
    for (const scale of [...new Set(SHOTS.map(s => s.scale))]) {
        const browser = await launch({width: 1440, height: 900, scale});
        try {
            for (const {width, height} of SHOTS.filter(s => s.scale === scale)) {
                const name = `${width}x${height}@${scale}`;
                const page = await open(browser, {width, height});
                if (width === 1440 && scale === 2) { await wait(900); await picture(page, `${name}-being-drawn`); }
                await until(page, 9000);
                await picture(page, name);
                // A corner of the word, and the lines under it, one picture pixel to one device pixel.
                const part = {width: Math.round(Math.min(width, 900 / scale)), height: Math.round(520 / scale)};
                await picture(page, `${name}-word`, {x: Math.round(width * 0.03), y: 0, ...part});
                await picture(page, `${name}-below`, {x: Math.round(width * 0.03), y: Math.round(height - part.height), ...part});
                console.log(`${name}: ${await painter(page)}`);
                complain(name, page);
                await page.close();
            }
            if (scale === 1) {
                // Each exhibit in the middle, in a window that shows all of it.
                const row = await open(browser, {width: 1440, height: 1380});
                await wait(6000);
                for (let i = 0; i < 6; i++) {
                    await row.evaluate(`document.querySelector('.hero canvas').focus({preventScroll: true})`);
                    await wait(4000);
                    const shown = await row.evaluate(`(() => { const s = document.querySelector('.hero .stage').stage; return s.describe().find(g => g.slot === ${i})?.name ?? 'none'; })()`);
                    await picture(row, `middle-${i}-${shown}`);
                    for (const type of ['rawKeyDown', 'keyUp']) await row.key(type, {key: 'ArrowRight', code: 'ArrowRight', windowsVirtualKeyCode: 39});
                    if (i === 0) { await wait(250); await picture(row, 'turning'); }
                }
                console.log(`after five turns: ${await painter(row)}`);
                complain('the row', row);
                await row.close();
                const still = await open(browser, {width: 1440, height: 900, reduced: true});
                await until(still, 5000);
                await picture(still, '1440x900@1-less-motion');
                complain('less motion', still);
                await still.close();
                const flat = await open(browser, {width: 1440, height: 900, query: '?renderer=2d'});
                await until(flat, 9000);
                await picture(flat, '1440x900@1-without-webgl');
                console.log(`without WebGL: ${await painter(flat)}`);
                complain('without WebGL', flat);
                await flat.close();
                const plain = await open(browser, {width: 1440, height: 900, script: false});
                await wait(1500);
                await picture(plain, '1440x900@1-without-scripts');
                await plain.close();
            }
        } finally { await browser.close(); }
    }
}
server.close();
if (problems.length) { console.log(problems.join('\n')); process.exit(1); }

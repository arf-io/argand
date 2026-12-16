// The browser's graphics processor as the SDK's shader painter (gallery/web/painter.mjs), in headless Chrome against the
// built site: what it draws, what it refuses, and what a program is told when there is none or it goes away.
//   node site/test/painter.mjs DIST-SITE
// CHROME names the browser. One that draws with the processor is enough.
import {createServer} from 'node:http';
import {readFileSync} from 'node:fs';
import {join, resolve} from 'node:path';
import {launch} from '../../tools/gallery/chrome.mjs';

const dist = resolve(process.argv[2] ?? 'dist-site');
const server = createServer((request, response) => {
    const script = request.url.split('?')[0] === '/painter.mjs';
    response.writeHead(200, {'content-type': script ? 'text/javascript' : 'text/html'});
    response.end(script ? readFileSync(join(dist, 'js/painter.mjs')) : '<!doctype html><title>painter</title>');
});
await new Promise(done => server.listen(0, '127.0.0.1', done));
let failed = 0;
const check = (what, right, found) => { console.log(`${right ? 'ok  ' : 'FAIL'} ${what}${found === undefined ? '' : `: ${JSON.stringify(found)}`}`); if (!right) failed++; };
const near = (a, b, by = 2) => a.every((v, i) => Math.abs(v - b[i]) <= by);
const browser = await launch({width: 400, height: 300, scale: 1});
try {
    const page = await browser.page('about:blank', {width: 400, height: 300});
    await page.call('Page.navigate', {url: `http://127.0.0.1:${server.address().port}/`});
    await page.waitFor(`document.title === 'painter'`, 20000);
    const got = JSON.parse(await page.evaluate(`(async () => {
        const {Painter, SourceError, painterImports} = await import('/painter.mjs'), out = {};
        const painter = new Painter(), W = 64, H = 32, px = new Uint8Array(W * H * 4), at = (x, y) => [...px.subarray((y * W + x) * 4, (y * W + x) * 4 + 4)];
        const frame = {columns: W, rows: H, scale: 1, frame: 0, time: 1, delta: .016, values: []};
        const slope = painter.compile('uniform float k; void mainImage(out vec4 c, in vec2 at) { c = vec4(at.y / iResolution.y, k, at.x / iResolution.x, 1.); }');
        painter.draw(slope, {...frame, values: [['k', new Float32Array([.5])], ['nobody', new Float32Array([1])]]}, px);
        out.slope = [at(0, 0), at(W - 1, H - 1)];
        painter.draw(painter.compile('void mainImage(out vec4 c, in vec2 at) { c = vec4(iResolution.x / 64., iTime, at.x / iResolution.x, 1.); }'), {...frame, scale: 2, time: .25}, px);
        out.scaled = at(W - 1, 0);
        try { painter.compile('void mainImage(out vec4 c, in vec2 at) {\\n c = nothing;\\n}'); } catch (error) { out.why = [error instanceof SourceError, error.message]; }

        const corners = (z, color, places = [[-1, 1], [1, 1], [-1, -1]]) => {
            const data = new ArrayBuffer(places.length * 28), f = new Float32Array(data), b = new Uint8Array(data);
            places.forEach(([x, y], i) => { f.set([x, y, z, 0, 0, 1], i * 7); b.set(color, i * 28 + 24); });
            return b;
        };
        const same = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1], view = {columns: W, rows: H, view: new Float32Array(same), project: new Float32Array(same),
            light: new Float32Array([0, 0, 0]), ambient: .2, tint: [255, 255, 255, 255], background: [1, 2, 3, 0], point: 1};
        // Nearer is in front, whichever is drawn first.
        const both = new Uint8Array(6 * 28);
        both.set(corners(-.5, [200, 100, 50, 255])); both.set(corners(.5, [9, 9, 250, 255]), 3 * 28);
        const model = painter.load(0, both);
        painter.drawModel(model, view, px); out.model = [at(2, 2), at(W - 2, H - 2)];
        painter.drawModel(model, {...view, light: new Float32Array([0, 0, 1])}, px); out.lit = at(2, 2);
        painter.drawModel(model, {...view, light: new Float32Array([0, 1, 0])}, px); out.dark = at(2, 2);
        const dot = painter.load(2, corners(0, [0, 255, 0, 255], [[0, 0]]));
        painter.drawModel(dot, {...view, point: 5}, px); out.dots = Array.from({length: W * H}, (_, i) => px[i * 4 + 3]).filter(Boolean).length;
        painter.draw(slope, {...frame, values: [['k', new Float32Array([1])]]}, px); out.after = at(0, 0);
        try { painter.draw(slope, {...frame, columns: 1 << 20, rows: 1}, px); out.huge = 'drawn'; } catch { out.huge = 'refused'; }

        // What a program gets.
        const state = {memory: new WebAssembly.Memory({initial: 2})}, all = new Uint8Array(state.memory.buffer), write = (to, text) => { const b = new TextEncoder().encode(text); all.set(b, to); return b.length; };
        const ours = painterImports(state, () => painter), none = painterImports(state, () => null);
        const good = write(0, 'void mainImage(out vec4 c, in vec2 at) { c = vec4(1., 0., 0., 1.); }');
        out.none = [none.gpu_compile(0, good, 0, 0), none.gpu_load(0, 0, 3)];
        const name = ours.gpu_compile(0, good, 0, 0);
        out.program = [name > 0, ours.gpu_draw(name, 4, 4, 1, 0, 0, 0, 0, 0, 4096), [...all.subarray(4096, 4100)]];
        ours.gpu_release(name);
        out.released = ours.gpu_draw(name, 4, 4, 1, 0, 0, 0, 0, 0, 4096);
        all.fill(0xff, 8192, 8300);
        const bad = write(0, 'nonsense');
        out.bad = [ours.gpu_compile(0, bad, 8192, 16), all.subarray(8192, 8208).indexOf(0) >= 0, all[8208]];
        // A model is left to the SDK where the processor would draw it anyway.
        painter.software = true; out.software = ours.gpu_load(0, 0, 3); painter.software = false;
        all.set(both, 16384);
        const loaded = ours.gpu_load(0, 16384, 6);
        new Float32Array(state.memory.buffer, 32768, 36).set([...same, ...same, 0, 0, 0, .2]);
        all.set([255, 255, 255, 255], 40000); all.set([0, 0, 0, 0], 40004);
        out.loaded = [loaded > 0, ours.gpu_model(loaded, 4, 4, 32768, 40000, 40004, 1, 4096), [...all.subarray(4096, 4100)]];
        ours.gpu_unload(loaded);
        out.unloaded = ours.gpu_model(loaded, 4, 4, 32768, 40000, 40004, 1, 4096);
        // The graphics processor goes away.
        painter.gl.getExtension('WEBGL_lose_context').loseContext();
        await new Promise(done => setTimeout(done, 100));
        write(0, 'void mainImage(out vec4 c, in vec2 at) { c = vec4(1.); }');
        out.lost = [ours.gpu_compile(0, good, 0, 0), ours.gpu_load(0, 16384, 6)];
        try { painter.draw(slope, frame, px); out.lostDraw = 'drawn'; } catch { out.lostDraw = 'refused'; }
        return JSON.stringify(out);
    })()`));
    check('a shader is the right way up, with a value of its own', near(got.slope[0], [251, 128, 2, 255], 3) && near(got.slope[1], [4, 128, 253, 255], 3), got.slope);
    check('with two points to a pixel the picture has the same size', near(got.scaled, [128, 64, 253, 255], 3), got.scaled);
    check('a fault is told with its line', got.why?.[0] && /:2:/.test(got.why[1]), got.why);
    check('a model has its colour, the nearer side in front, over clear ground', near(got.model[0], [200, 100, 50, 255]) && got.model[1][3] === 0, got.model);
    check('light from the front leaves the colour', near(got.lit, [200, 100, 50, 255]), got.lit);
    check('light from elsewhere leaves a fifth of it', got.dark[0] > 80 && got.dark[0] < 110, got.dark);
    check('a point has its size', got.dots >= 16 && got.dots <= 36, got.dots);
    check('a shader after a model is whole', near(got.after, [251, 255, 2, 255], 3), got.after);
    check('a picture too large is refused', got.huge === 'refused');
    check('without one a program is told so', got.none.every(v => v === -1), got.none);
    check('a program draws into its own memory', got.program[0] && got.program[1] === 0 && near(got.program[2], [255, 0, 0, 255]), got.program);
    check('what was released draws no more', got.released === -3, got.released);
    check('a fault stays inside the room there is for it', got.bad[0] === -2 && got.bad[1] && got.bad[2] === 0xff, got.bad);
    check('a model is left to the SDK on a software renderer', got.software === -1, got.software);
    check('a program draws a model into its own memory', got.loaded[0] && got.loaded[1] === 0 && near(got.loaded[2], [200, 100, 50, 255]), got.loaded);
    check('what was unloaded draws no more', got.unloaded === -3, got.unloaded);
    check('when it is lost a program is told so', got.lost.every(v => v === -1) && got.lostDraw === 'refused', [got.lost, got.lostDraw]);
} finally {
    await browser.close();
    server.close();
}
if (failed) { console.log(`${failed} failed`); process.exit(1); }
console.log('painter: ok');

// What each page program costs per frame: the processor time it takes to make one frame of a page-sized stage,
// run outside a browser with the site's own host module, and optionally where that time goes.
//
//   node site/test/page-speed.mjs DIST-SITE [--build NAME=WASM-DIR]... [--columns N] [--rows N]
//                                [--frames N] [--rounds N] [--budget MS] [--profile] [--changes] [--compare] [--skip-check] [--only NAME,...]
//
// DIST-SITE is a built site (node site/build.mjs). Its js/host.mjs runs the programs. Each --build names a folder
// holding front.wasm, gallery.wasm, play.wasm and studio.wasm; the default is DIST-SITE/wasm. Builds are measured
// in turn within each round, so a change in the machine's speed falls on all of them alike.
//
// Processor time, not wall-clock time: a frame is charged only for the time this process ran. With --budget, a
// program whose median frame costs more than that many milliseconds fails the run.
//
// --profile samples each program and prints the functions it spends its own time in (link the programs without
// -Wl,--strip-debug to see their names).
import {readFileSync} from 'node:fs';
import {resolve} from 'node:path';
import {pathToFileURL} from 'node:url';
import {Session} from 'node:inspector/promises';

const argv = process.argv.slice(2);
const option = (name, fallback) => { const i = argv.indexOf('--' + name); return i < 0 ? fallback : argv[i + 1]; };
const site = resolve(argv[0] ?? 'dist-site');
const builds = argv.flatMap((a, i) => argv[i - 1] === '--build' ? [a.split('=')] : []);
if (!builds.length) builds.push(['site', `${site}/wasm`]);
const COLUMNS = Number(option('columns', 200)), ROWS = Number(option('rows', 56));
const FRAMES = Number(option('frames', 120)), ROUNDS = Number(option('rounds', 2)), WARM = 30;
const STEP = 1e6 / 60;                                   // the application's clock moves as it does at 60 frames a second
const budget = option('budget', null) === null ? null : Number(option('budget'));
const only = option('only', null)?.split(',');
const profile = argv.includes('--profile');
const changes = argv.includes('--changes');
const compare = argv.includes('--compare');
const skipCheck = argv.includes('--skip-check');

// The host fetches its program; here it is read from the folder named.
globalThis.fetch = async url => new Response(readFileSync(String(url).split('?')[0]), {headers: {'content-type': 'application/wasm'}});
const {App} = await import(pathToFileURL(`${site}/js/host.mjs`).href);

const exhibits = readFileSync(new URL('../../apps/exhibits/ORDER', import.meta.url), 'utf8').split('\n').map(s => s.trim()).filter(Boolean);
const cases = [['front', 'front', []], ['gallery', 'gallery', []],
               ...exhibits.map(name => [`gallery ${name}`, 'gallery', ['--exhibit', name, '--inside']]),
               ['play', 'play', ['signal']], ['studio', 'studio', []]].filter(([name]) => !only || only.includes(name));

const cpu = () => { const u = process.cpuUsage(); return (u.user + u.system) / 1000; };
const median = values => [...values].sort((a, b) => a - b)[values.length >> 1];
const tenth = values => [...values].sort((a, b) => a - b)[Math.floor(values.length * 0.9)];

async function frames(dir, program, args, count, each) {
    const app = await App.start(`${dir}/${program}.wasm`, {args});
    let t = 0;
    for (let i = 0; i < WARM; i++) { app.frame(t, COLUMNS, ROWS); t += STEP; }
    for (let i = 0; i < count; i++) {
        const before = cpu();
        app.frame(t, COLUMNS, ROWS);
        each(cpu() - before);
        t += STEP;
    }
    // The program's memory only grows, so its size at the end is the most it held. Programs built before scenes kept
    // an unchanged frame do not count their scene renders.
    const renders = app.x.argand_kit_web_scene_renders;
    return {held: app.x.memory ? app.x.memory.buffer.byteLength : 0,
            scenes: renders ? [renders(1), renders(0)] : null};
}

const machine = `${COLUMNS} by ${ROWS} cells, ${FRAMES} frames a round, ${ROUNDS} rounds`;
if (compare || skipCheck) {
    // Two builds through the same timeline must show the same frames, cell for cell and cluster for cluster.
    // The first build is the reference. Exits 1 on any difference.
    // --skip-check compares one build with itself: drawing every frame (the page publishes each one and every scene
    // is painted each time, through argand_kit_app_every_frame) against skipping what did not change.
    if (skipCheck ? builds.length !== 1 : builds.length !== 2) { console.log('--compare needs two --build NAME=DIR, --skip-check one'); process.exit(2); }
    const [[nameA, dirA], [nameB, dirB]] = skipCheck ? [[`${builds[0][0]} drawing every frame`, builds[0][1]], [`${builds[0][0]} skipping unchanged frames`, builds[0][1]]] : builds;
    console.log(`${nameB} against ${nameA}: ${FRAMES} frames after ${WARM}, ${COLUMNS} by ${ROWS} cells, at 60 a second, with input`);
    // Programs read the wall clock and random numbers, so each build runs alone from the same start: a clock that
    // follows the frame time and the same random stream. A difference left is the build's.
    const fixed = {us: 0, state: 0};
    Date.now = () => 1767225600000 + fixed.us / 1000;
    performance.now = () => fixed.us / 1000;
    Object.defineProperty(crypto, 'getRandomValues', {configurable: true, value: array => {
        const bytes = new Uint8Array(array.buffer, array.byteOffset, array.byteLength);
        for (let i = 0; i < bytes.length; i++) {
            let x = fixed.state = (fixed.state + 0x9e3779b9) >>> 0;
            x = Math.imul(x ^ (x >>> 16), 0x85ebca6b); x = Math.imul(x ^ (x >>> 13), 0xc2b2ae35);
            bytes[i] = (x ^ (x >>> 16)) & 255;
        }
        return array;
    }});
    const run = async (dir, program, args, every = false) => {
        fixed.us = 0; fixed.state = 1;
        const app = await App.start(`${dir}/${program}.wasm`, {args});
        if (every) app.x.argand_kit_web_every_frame(1);
        const frames = [];
        for (let i = 0, t = 0; i < WARM + FRAMES; i++, t += STEP) {
            fixed.us = t;
            // The same input reaches both builds at the same frames, so a frame skipped wrongly after input shows.
            const k = i - WARM, x = 20, y = 10;
            if (k === 10) app.pointer(0, x, y);
            if (k === 20) { app.pointer(1, x, y, 1, 1); app.pointer(2, x, y, 1, 0); }
            if (k === 30) app.wheel(x, y, 0, 3);
            if (k === 40) app.key(0x11000d);
            if (k === 50) app.text('n');
            if (k === 100) app.reduced = true;
            if (k === 130) app.reduced = false;
            if (k === 140) app.key(0x110002);
            const resized = k >= 60 && k < 90;
            const f = app.frame(t, resized ? COLUMNS - 40 : COLUMNS, resized ? ROWS - 8 : ROWS);
            frames.push({cells: f.cells.slice(), clusters: new Map(f.clusters)});
        }
        return frames;
    };
    let failures = 0;
    for (const [name, program, args] of cases) {
        try {
            const framesA = await run(dirA, program, args, skipCheck), framesB = await run(dirB, program, args);
            let differing = 0, first = -1, worst = 0;
            for (let i = 0; i < WARM + FRAMES; i++) {
                const fa = framesA[i], fb = framesB[i];
                let cells = 0;
                if (fa.cells.length !== fb.cells.length) cells += Math.max(fa.cells.length, fb.cells.length) / 4;
                for (let c = 0; c < fa.cells.length; c++) if (fa.cells[c] !== fb.cells[c]) { cells++; c |= 3; }
                for (const [k, v] of fa.clusters) if (fb.clusters.get(k) !== v) cells++;
                if (fb.clusters.size !== fa.clusters.size) cells++;
                if (cells) { differing++; worst = Math.max(worst, cells); if (first < 0) first = i; }
            }
            if (differing) failures++;
            console.log(`  ${name.padEnd(20)} ${differing ? `${differing} frames differ, from frame ${first}, at most ${worst} cells` : 'every frame identical'}`);
        } catch (error) { failures++; console.log(`  ${name}: ${String(error).slice(0, 100)}`); }
    }
    if (failures) process.exit(1);
} else if (changes) {
    // How much of each frame differs from the one before: the share of cells, on average and at most, and the
    // share of frames in which nothing changed at all. Work that follows changes can only save what does not change.
    console.log(`cells that differ from the previous frame, ${COLUMNS} by ${ROWS} cells, ${FRAMES} frames at 60 a second`);
    const [, dir] = builds[builds.length - 1];
    for (const [name, program, args] of cases) {
        try {
            const app = await App.start(`${dir}/${program}.wasm`, {args});
            let t = 0, previous = null, sum = 0, most = 0, still = 0;
            for (let i = 0; i < WARM; i++) { app.frame(t, COLUMNS, ROWS); t += STEP; }
            for (let i = 0; i <= FRAMES; i++) {
                const {cells} = app.frame(t, COLUMNS, ROWS);
                t += STEP;
                if (previous) {
                    let differ = 0;
                    for (let c = 0; c < cells.length; c += 4)
                        if (cells[c] !== previous[c] || cells[c + 1] !== previous[c + 1] || cells[c + 2] !== previous[c + 2] ||
                            cells[c + 3] !== previous[c + 3]) differ++;
                    const share = differ / (cells.length / 4);
                    sum += share; most = Math.max(most, share); if (!differ) still++;
                }
                previous = cells;
            }
            console.log(`  ${name.padEnd(20)} ${(100 * sum / FRAMES).toFixed(1).padStart(5)}% of cells a frame on average, ` +
                        `${(100 * most).toFixed(1).padStart(5)}% at most; ${(100 * still / FRAMES).toFixed(0).padStart(3)}% of frames unchanged`);
        } catch (error) { console.log(`  ${name}: ${String(error).slice(0, 100)}`); }
    }
} else if (!profile) {
    console.log(`processor milliseconds per frame, ${machine}: median (9 in 10 under), the memory the program grew to, and scene renders that kept their frame`);
    const seen = new Map(), memory = new Map();
    for (let round = 0; round < ROUNDS; round++)
        for (const [name, program, args] of cases)
            for (const [build, dir] of builds) {
                const key = `${name}\t${build}`;
                if (!seen.has(key)) seen.set(key, []);
                try { memory.set(key, await frames(dir, program, args, FRAMES, ms => seen.get(key).push(ms))); }
                catch (error) { seen.set(key, String(error).slice(0, 100)); }
            }
    let over = [];
    for (const [name] of cases) {
        const line = builds.map(([build]) => {
            const got = seen.get(`${name}\t${build}`);
            if (typeof got === 'string') { over.push(`${name} (${build}): ${got}`); return `${build} failed`; }
            const m = median(got);
            if (budget !== null && m > budget) over.push(`${name} (${build}): ${m.toFixed(1)} ms`);
            const {held, scenes} = memory.get(`${name}\t${build}`);
            return `${build} ${m.toFixed(1)} (${tenth(got).toFixed(1)})${held ? ` ${(held / 1048576).toFixed(0)} MB` : ''}` +
                   (scenes && scenes[1] ? ` kept ${scenes[0]} of ${scenes[1]}` : '');
        });
        console.log(`  ${name.padEnd(20)} ${line.join('   ')}`);
    }
    if (budget !== null) {
        if (over.length) { console.log(`over the budget of ${budget} ms a frame:\n  ${over.join('\n  ')}`); process.exit(1); }
        console.log(`every program's median frame is under the budget of ${budget} ms`);
    } else if (over.length) {
        console.log(`programs that did not run:\n  ${over.join('\n  ')}`);
        process.exit(1);
    }
} else {
    const session = new Session();
    session.connect();
    await session.post('Profiler.enable');
    await session.post('Profiler.setSamplingInterval', {interval: 200});
    const [build, dir] = builds[builds.length - 1];
    for (const [name, program, args] of cases) {
        await session.post('Profiler.start');
        let spent = 0;
        try { await frames(dir, program, args, FRAMES, ms => { spent += ms; }); }
        catch (error) { console.log(`${name}: ${String(error).slice(0, 100)}`); continue; }
        const {profile: p} = await session.post('Profiler.stop');
        const self = new Map(), byId = new Map(p.nodes.map(n => [n.id, n]));
        const hits = new Map();
        for (const id of p.samples) hits.set(id, (hits.get(id) ?? 0) + 1);
        let total = 0;
        for (const [id, n] of hits) {
            const f = byId.get(id).callFrame;
            const label = (f.functionName || '(anonymous)') + (f.url.startsWith('wasm') ? '' : f.url ? ` ${f.url.split('/').pop().split('?')[0]}:${f.lineNumber + 1}` : '');
            self.set(label, (self.get(label) ?? 0) + n);
            total += n;
        }
        console.log(`\n${name} (${build}): ${(spent / FRAMES).toFixed(1)} processor ms a frame; where its own time goes:`);
        for (const [label, n] of [...self].sort((a, b) => b[1] - a[1]).slice(0, 22))
            console.log(`  ${(100 * n / total).toFixed(1).padStart(5)}%  ${label}`);
        // The same samples as a tree from the frame down: each function with the share of the time it and what it
        // calls take, its callers' paths merged, down to the branches under 2%.
        const own = new Map(), called = n => n.callFrame.functionName || '(anonymous)';
        const under = n => own.get(n.id) ?? own.set(n.id, (hits.get(n.id) ?? 0) + (n.children ?? []).reduce((sum, c) => sum + under(byId.get(c)), 0)).get(n.id);
        const merged = new Map();                      // path of names -> samples
        const walk = (n, path) => {
            const here = path ? `${path} > ${called(n)}` : called(n);
            merged.set(here, (merged.get(here) ?? 0) + under(n));
            for (const c of n.children ?? []) walk(byId.get(c), here);
        };
        for (const n of p.nodes) if (called(n) === 'argand_kit_web_frame' && !p.nodes.some(m => (m.children ?? []).includes(n.id) && called(m) === 'argand_kit_web_frame')) walk(n, '');
        console.log(`  the frame as a tree, with what each calls (2% and over):`);
        for (const [path, n] of [...merged].filter(([, n]) => n / total >= 0.02).sort(([a], [b]) => a < b ? -1 : 1)) {
            const depth = path.split(' > ').length - 1;
            if (depth > 7) continue;
            console.log(`  ${(100 * n / total).toFixed(1).padStart(5)}%  ${'  '.repeat(depth)}${path.split(' > ').pop()}`);
        }
    }
}

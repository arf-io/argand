// The programs of the front page, run outside a browser with the site's host module: that the page is handed only the
// cells that changed, that everything they draw is cells, and what a picture costs.
//
//   node site/test/front-program.mjs DIST-SITE [--only wide|passages|others]
//
// DIST-SITE is a built site (node site/build.mjs). Its two longest parts can be run apart from the others, and all three
// beside each other: every stop in a very wide window, and the passages between them. Without --only all of it is run.
import {readFileSync} from 'node:fs';
import {resolve} from 'node:path';
import {pathToFileURL} from 'node:url';

const site = resolve(process.argv[2] ?? 'dist-site');
globalThis.fetch = async url => new Response(readFileSync(String(url).split('?')[0]), {headers: {'content-type': 'application/wasm'}});
const {App, KEY} = await import(pathToFileURL(`${site}/js/host.mjs`).href);
const EXHIBITS = ['orrery', 'prompts', 'signal', 'oblique', 'departures', 'radio'];
const PARTS = ['wide', 'passages', 'others'], only = process.argv.includes('--only') ? process.argv[process.argv.indexOf('--only') + 1] : null;
if (only !== null && !PARTS.includes(only)) { console.error(`--only is one of ${PARTS.join(', ')}`); process.exit(2); }
const wanted = part => only === null || only === part;
let failed = 0;
const check = (what, right, found = '') => { console.log(`${right ? 'ok  ' : 'FAIL'} ${what}${right && found === '' ? '' : `: ${found}`}`); if (!right) failed++; };
const {storyOf} = await import('../pages.mjs');
const story = storyOf(readFileSync(new URL('../../apps/front/story.h', import.meta.url), 'utf8'));
const start = (name, args = [], env = {}) => App.start(`${site}/wasm/${name}.wasm`, {args, env});

// The characters that are parts of a cell: blocks, sextants, wedges, octants, braille, corner triangles.
const part = c => (c >= 0x2580 && c <= 0x259f) || (c >= 0x1fb00 && c <= 0x1fbff) || (c >= 0x1cd00 && c <= 0x1cfff) || (c >= 0x2800 && c <= 0x28ff) || (c >= 0x25e2 && c <= 0x25e5);
// A line as somebody reads it, without the sky behind it.
const line = (cells, columns, y) => String.fromCodePoint(...Array.from({length: columns}, (_, x) => { const c = cells[(y * columns + x) * 4]; return !c || part(c) ? 32 : c; }));
const light = v => 0.2126 * (v >> 16 & 255) + 0.7152 * (v >> 8 & 255) + 0.0722 * (v & 255);
// How many cells have something that stands out of their ground: a star, or a piece of its streak.
// Only near the two sides, where the front has no word.
const stars = (cells, columns) => { let n = 0; for (let k = 0; k < cells.length; k += 4) if (Math.abs(k / 4 % columns / columns - 0.5) > 0.36 && part(cells[k]) && Math.abs(light(cells[k + 1]) - light(cells[k + 2])) > 40) n++; return n; };

// Departures shows the time of day, and two programs that read the machine's clock one after the other can read two
// seconds. Here it is a clock of the test's own, the same for both.
const day = {ms: 0};
Date.now = () => 1767225600000 + day.ms;

// Applying only the changes gives the grid that painting and reading every cell gives, at every picture, also while
// somebody points, turns and changes the colours.
async function same(name, args, columns, rows) {
    const some = await start(name, args), whole = await start(name, args);
    whole.x.argand_kit_web_every_frame(1);
    const acts = {80: app => app.pointer(0, columns - 12, 1), 110: app => app.pointer(0, columns >> 1, rows >> 1), 150: app => app.key(0x11000d),
                  180: app => app.pointer(0, 2, rows - 1), 200: app => app.key(0x76, 0, 'v')};
    const grid = new Uint32Array(columns * rows * 4), texts = new Map();
    let wrong = 0, sent = 0, pictures = 0;
    for (let i = 0; i < 240; i++) {
        for (const app of [some, whole]) if (name === 'front') { acts[i]?.(app); app.scrolled(i / 12); }
        const t = i * 1e6 / 60;
        day.ms = t / 1000;
        const change = some.change(t, columns, rows), frame = whole.frame(t, columns, rows);
        if (change) {
            let from = 0;
            for (let r = 0; r < change.runs.length; r += 3)
                for (let x = change.runs[r + 1]; x < change.runs[r + 2]; x++, from++) {
                    const k = change.runs[r] * columns + x;
                    grid.set(change.words.subarray(from * 4, from * 4 + 4), k * 4);
                    if (change.texts.has(k)) texts.set(k, change.texts.get(k)); else texts.delete(k);
                }
            sent += from; pictures++;
        }
        if (frame.cells.some((v, k) => v !== grid[k])) wrong++;
        for (const [k, text] of frame.clusters) if (texts.get(k) !== text) { wrong++; break; }
    }
    check(`${name} ${args.join(' ')}: the changes alone make the same ${columns} by ${rows} cells in 240 pictures`, !wrong, wrong ? `${wrong} differ` : `${pictures} changed, ${sent} cells sent of ${240 * columns * rows}`);
}
if (wanted('others')) await same('front', [], 144, 62);
if (wanted('others')) for (const id of EXHIBITS) await same('play', [id], 154, 43);

// Where each stop of the front is, in windows of scrolling: as the program itself says when somebody steps through it.
const places = [];
{
    const app = await start('front');
    let t = 0;
    const settle = at => { app.scrolled(at); for (let i = 0; i < 30; i++, t += 5e4) app.change(t, 144, 62); };
    places.push(0);
    for (settle(0); places.length < story.stops.length; settle(places.at(-1))) {
        app.key(KEY.ArrowDown);
        app.change(t += 1e6 / 60, 144, 62);
        const next = app.scrollWanted();
        if (next === null || next <= places.at(-1)) break;
        places.push(next);
    }
    check('the arrows step through every stop, one after another', places.length === story.stops.length, `${places.length} of ${story.stops.length}, in ${app.scrollLength.toFixed(1)} windows`);
    check('and the page is long enough for the last', places.at(-1) < app.scrollLength);
}
// The front in a window of itself (--tour): no page scrolls it there, so it goes from one stop to the next by itself, five
// seconds at each, and the keys take it on from where they take it. Without --tour, nobody scrolling, it stays.
if (wanted('others')) {
    const says = (app, t, stop) => {
        app.x.argand_kit_web_every_frame(1);
        const cells = app.frame(t, 144, 62).cells, read = Array.from({length: 62}, (_, y) => line(cells, 144, y)).join(' ').replace(/\s+/g, ' ');
        app.x.argand_kit_web_every_frame(0);
        let from = 0;
        for (const word of story.stops[stop].text.split(' ')) { from = read.indexOf(word, from); if (from < 0) return false; }
        return true;
    };
    const run = async (args, until, keys = {}) => {
        const app = await start('front', args);
        for (let t = 0; t <= until; t += 5e4) { keys[t]?.(app); app.change(t, 144, 62); }
        return app;
    };
    const last = story.stops.length - 1;
    check('a touring front is at the top for five seconds', !says(await run(['--tour'], 4e6), 4e6, 1));
    check('then at the next stop, by itself', says(await run(['--tour'], 8e6), 8e6, 1));
    check('a front that nobody scrolls, without --tour, stays at the top', !says(await run([], 8e6), 8e6, 1));
    check('a touring front goes where the arrows take it', says(await run(['--tour'], 1.1e7, {[8e6]: app => app.key(KEY.ArrowDown)}), 1.1e7, 2));
    const end = await run(['--tour'], 4e6, {[1e6]: app => app.key(KEY.End)});
    check('and to the last stop with End', says(end, 4e6, last));
    for (let t = 4e6; t <= 9e6; t += 5e4) end.change(t, 144, 62);
    check('from which it goes to the top again', !says(end, 9e6, last) && !says(end, 9e6, last - 1));
}
// The front somewhere on the page, once it has settled there.
const at = async (place, columns, rows, {reduced = false, from = place} = {}) => {
    const app = await start('front');
    app.reduced = reduced;
    // A step of 50 ms is enough for it to settle.
    for (let i = 0; i < 80; i++) { app.scrolled(i < 20 ? from : place); app.change(i * 5e4, columns, rows); }
    app.x.argand_kit_web_every_frame(1);
    return {app, frame: app.frame(4e6, columns, rows), screens: app.screens()};
};

for (const [columns, rows] of [[144, 62], [256, 88], [55, 62]]) {
    if (!wanted(columns > 200 ? 'wide' : 'others')) continue;
    const size = `${columns} by ${rows}`, app = await start('front');
    let t = 0, sent = 0, pictures = 0;
    for (; t < 5; t += 1 / 60) app.change(t * 1e6, columns, rows);
    const before = process.cpuUsage();
    for (; t < 8; t += 1 / 60) { const change = app.change(t * 1e6, columns, rows); if (change) { pictures++; sent += change.words.length / 4; } }
    const spent = process.cpuUsage(before);
    app.x.argand_kit_web_every_frame(1);
    const shown = app.frame(8e6, columns, rows).cells, drawn = Array.from({length: columns * rows}, (_, k) => shown[k * 4]).filter(part).length;
    check(`${size}: the word and the sky are drawn in parts of cells`, drawn > columns, `${drawn} cells`);
    console.log(`     ${((spent.user + spent.system) / 1000 / 180).toFixed(1)} processor milliseconds a picture, in which ${Math.round(sent / pictures)} of ${columns * rows} cells change`);

    // Every stop says its words, whole, at every width; and where a program hangs it is named, in whole cells.
    const missing = [], unnamed = [];
    for (const [i, stop] of story.stops.entries()) {
        const {app, frame: {cells}, screens} = await at(places[i], columns, rows);
        const said = Array.from({length: rows}, (_, y) => line(cells, columns, y)).join(' ').replace(/\s+/g, ' ');
        // What hangs beside the text shares its rows, so the words are looked for in their order.
        let from = 0;
        for (const word of i ? stop.text.split(' ') : []) { const found = said.indexOf(word, from); if (found < 0) { missing.push(`${stop.heading}: ${word}`); break; } from = stop.piece || stop.kind !== 'STOP_PICTURE' ? 0 : found; }
        if (!stop.piece) continue;
        let named = false;
        for (let k = 5; k + 8 <= screens.length; k += 8) if (screens[k + 7]) named = app.name(screens[k + 1]) === stop.piece && [2, 3, 4, 5].every(j => Number.isInteger(screens[k + j]));
        if (!named) unnamed.push(stop.piece);
    }
    check(`${size}: every stop says all its words`, !missing.length, missing.join(', '));
    check(`${size}: each program is named where it hangs, in whole cells`, !unnamed.length, unnamed.join(', '));

    const still = await start('front');
    still.reduced = true;
    still.change(0, columns, rows);
    still.screens();
    let again = 0;
    for (let i = 1; i < 120; i++) { if (still.change(i * 1e6 / 60 + 5e6, columns, rows)) again++; if (still.screens()) again++; }
    check(`${size}: less motion draws one picture and rests`, again <= 2, `${again} changes after the first`);
}

// The scroll moves it, both ways: what stands in the middle of a passage is the same whether somebody came from above or
// from below. And each passage shows something other than the stops on its two sides.
if (wanted('passages')) {
    const same = (a, b) => { let n = 0; for (let k = 0; k < a.length; k += 4) if (a[k] === b[k] && a[k + 1] === b[k + 1] && a[k + 2] === b[k + 2]) n++; return n * 4 / a.length; };
    const ways = [], plain = [];
    let here = await at(places[0], 100, 40);
    for (let i = 0; i + 1 < places.length; i++) {
        const middle = places[i + 1] - 0.9;             // a passage ends where the next stop begins
        const [down, up, next] = await Promise.all([at(middle, 100, 40, {from: places[i]}), at(middle, 100, 40, {from: places[i + 1]}), at(places[i + 1], 100, 40)]);
        if (same(down.frame.cells, up.frame.cells) < 0.97) ways.push(`${story.stops[i].heading} ${same(down.frame.cells, up.frame.cells).toFixed(2)}`);
        if (same(down.frame.cells, here.frame.cells) > 0.97 || same(down.frame.cells, next.frame.cells) > 0.97) plain.push(story.stops[i].heading);
        here = next;                                    // the stop that one passage goes to is where the next begins
    }
    check('a passage looks the same whichever way it is scrolled', !ways.length, ways.join(', '));
    check('and differs from the stops on both its sides', !plain.length, plain.join(', '));
}
if (!wanted('others')) process.exit(failed ? 1 : 0);

// The characters that all is drawn with are somebody's to choose, and the programs that hang are told.
{
    const app = await start('front'), told = new Set();
    for (let i = 0; i < 20; i++) { app.key(0x76, 0, 'v'); app.change(i * 1e5 + 5e6, 144, 62); const n = app.screens(); if (n) told.add(n[4]); }
    check('V goes through the ways to draw', told.size >= 8, `${told.size} of them`);
}

// A model is cells too: drawn in parts of them, and a drag turns it. It is late, so the first frame has only the stars.
{
    const app = await start('play', ['orrery']), glyphs = t => { const {cells} = app.frame(t * 1e6, 154, 43); return Array.from({length: 154 * 43}, (_, k) => cells[k * 4]); };
    const empty = glyphs(0).filter(part).length, before = glyphs(3), drawn = before.filter(part).length;
    check('orrery: the model is not there at first', empty < drawn / 2, `${empty} cells, the stars'`);
    check('orrery: the model is drawn in parts of cells', drawn > 200, `${drawn} cells`);
    app.pointer(0, 77, 20); app.pointer(1, 77, 20, 1, 1);
    for (let i = 1; i <= 10; i++) app.pointer(0, 77 + i * 3, 20, 0, 1);
    app.pointer(2, 107, 20, 1, 0);
    const turned = glyphs(3 + 1 / 60).filter((c, k) => c !== before[k]).length;
    check('orrery: a drag turns it', turned > 100, `${turned} cells have another character`);
}

// A field of stars that drifts past the camera never runs out: as many stand out after an hour as in the first minute. Each
// count is the mean of a minute, since a few more or fewer pass the edges at any moment.
for (const [name, args, columns, rows] of [['front', [], 144, 62], ['play', ['oblique'], 154, 43]]) {
    const app = await start(name, args), counts = [], what = args[0] ?? name;
    app.x.argand_kit_web_every_frame(1);
    for (const at of [5, 70, 140, 300, 900, 1800, 3600]) {
        let sum = 0;
        for (let i = 0; i < 30; i++) sum += stars(app.frame((at + i * 2) * 1e6, columns, rows).cells, columns);
        counts.push(Math.round(sum / 30));
    }
    check(`${what}: as many stars stand out in every minute, up to one after an hour, as in the first`,
          counts[0] > 15 && Math.min(...counts) > counts[0] * 0.7 && Math.max(...counts) < counts[0] * 1.4, counts.join(', '));
}

// Less motion: an exhibit that only moves stands still. What shows something arriving goes on showing it.
for (const id of EXHIBITS) {
    const app = await start('play', [id], {ARGAND_KIT_PACE: 'display'});
    app.reduced = true;
    let again = 0;
    for (let i = 0; i < 300; i++) {
        day.ms = i * 1e3 / 60;
        if (app.change(i * 1e6 / 60, 154, 43) && i >= 120) again++;
    }
    if (['orrery', 'oblique', 'radio'].includes(id)) check(`${id}: stands with less motion`, again === 0, `${again} changes in three seconds`);
    else console.log(`     ${id}, with less motion: ${again} changes in three seconds`);
}

// A program that is not there yet: its place says what is going on, and invites only to what can be done. With less motion
// too each change is drawn, and nothing in between.
{
    const states = [
        ['loading', [1, 0, 37], 'Loading, 37% of it is here'], ['loading, nobody knows how far', [1, 0, -1], 'Loading'],
        ['starting', [2, 1, 100], 'Starting'], ['trying once more', [4, 0, -1], 'It did not load. Trying once more.'],
        ['its start tried once more', [4, 1, -1], 'It did not start. Trying once more.'], ['failed', [5, 0, -1], 'It did not load.'],
        ['its start failed', [5, 1, -1], 'It did not start.'], ['ready', [3, 1, 100], 'Click to use.'],
        ['only when asked', [6, 0, -1], 'Its program is fetched when you ask.'],
    ];
    const stop = story.stops.findIndex(({piece}) => EXHIBITS.includes(piece));
    for (const [columns, rows] of [[53, 57], [144, 56]]) for (const reduced of [false, true]) {
        const {app} = await at(places[stop], columns, rows, {reduced}), wrong = [];
        app.x.argand_kit_web_every_frame(0);
        let t = 4e6, again = 0;
        for (; t < 6e6; t += 5e4) app.change(t, columns, rows);
        for (const [name, [state, came, percent], says] of states) {
            for (let i = 0; i < 16; i++) app.x.argand_kit_web_part(i, state, came, percent);
            let pictures = 0;
            for (let i = 0; i < 20; i++, t += 5e4) if (app.change(t, columns, rows)) pictures++;
            app.x.argand_kit_web_every_frame(1);
            const {cells} = app.frame(t, columns, rows), read = Array.from({length: rows}, (_, y) => line(cells, columns, y)).join('\n');
            app.x.argand_kit_web_every_frame(0);
            app.change(t, columns, rows);
            if (!read.includes(says)) wrong.push(`${name}: not said`);
            if (/Click to use/.test(read) !== (state === 3)) wrong.push(`${name}: "Click to use"`);
            if (/Try again/.test(read) !== (state === 5)) wrong.push(`${name}: "Try again"`);
            if (/Load it/.test(read) !== (state === 6)) wrong.push(`${name}: "Load it"`);
            if (reduced && pictures !== 1) wrong.push(`${name}: ${pictures} pictures`);
            if (state === 5 || state === 6) { app.key(KEY.Enter); app.change(t += 5e4, columns, rows); if (app.x.argand_kit_web_part_again() >= 0) again++; else wrong.push(`${name}: Enter does not ask for it`); }
        }
        check(`${columns} by ${rows}${reduced ? ', less motion' : ''}: a place says how far its program is, and invites only to what can be done`, !wrong.length && again === 3, wrong.join('; '));
    }
}

// When the programs are fetched is the visitor's to choose, at the foot of the page: which of them it is stands there with
// what it means, and P goes through them. Where nothing is fetched, as in a terminal, nothing is asked.
{
    const stop = story.stops.findIndex(({kind}) => kind === 'STOP_FOOT'), MEANS = ['While you read, to be there when you come.', 'Each one when you come to its place.', 'Nothing of one before you ask for it.'], LABELS = ['early', 'when reached', 'only when asked'];
    for (const [columns, rows] of [[51, 52], [55, 60], [80, 40], [144, 56], [200, 62]]) {
        const {app, frame} = await at(places[stop], columns, rows), wrong = [];
        const read = cells => Array.from({length: rows}, (_, y) => line(cells, columns, y));
        if (read(frame.cells).some(row => row.includes('programs load'))) wrong.push('it is asked where nothing is fetched');
        app.key(0x70, 0, 'p');
        if (app.x.argand_kit_web_parts_when() !== 0) wrong.push('P chose where nothing is fetched');
        let t = 9e6;
        app.x.argand_kit_web_parts_when_is(1);
        for (const now of [0, 1, 2, 0]) {
            app.x.argand_kit_web_every_frame(1);
            const rowsNow = read(app.frame(t += 5e4, columns, rows).cells), at = rowsNow.findIndex(row => row.includes('programs load'));
            if (app.x.argand_kit_web_parts_when() !== now + 1) wrong.push(`P chose ${app.x.argand_kit_web_parts_when()} and not ${now + 1}`);
            if (at < 0 || !rowsNow[at].includes(LABELS[now]) || !rowsNow[at + 1].includes(MEANS[now])) wrong.push(`${LABELS[now]}: ${at < 0 ? 'not there' : rowsNow[at].trim() + ' / ' + rowsNow[at + 1].trim()}`);
            for (const way of story.ways.filter(way => ['FROM_SITE', 'FROM_BOOKS', 'FROM_SOURCE'].includes(way.from))) if (!rowsNow.some(row => row.includes(way.label))) wrong.push(`no room for ${way.label}`);
            app.key(0x70, 0, 'p');
        }
        app.key(0x50, 0, 'P');
        if (app.x.argand_kit_web_parts_when() !== 1) wrong.push('P backwards does not go back');
        check(`${columns} by ${rows}: when programs are fetched is chosen at the foot, and it says what that means`, !wrong.length, wrong.join('; '));
    }
}

// One program in every place there is a host for: at the same moment, whatever is around it, in every window.
{
    const stop = story.stops.findIndex(({kind}) => kind === 'STOP_WHERE'), ways = story.ways.filter(way => way.from === 'FROM_WHERE');
    for (const [columns, rows] of [[45, 40], [48, 57], [53, 57], [60, 40], [80, 24], [100, 30], [144, 40], [144, 56], [256, 88]]) {
        const {frame: {cells}} = await at(places[stop], columns, rows), read = Array.from({length: rows}, (_, y) => line(cells, columns, y));
        const missing = ways.filter(way => !read.some(row => row.includes(way.label))).map(way => way.label);
        const clocks = read.flatMap(row => [...row.matchAll(/\btide +(\d\d:\d\d\.\d)/g)].map(found => found[1]));
        check(`${columns} by ${rows}: a program is in five places at one moment`, !missing.length && clocks.length === ways.length && new Set(clocks).size === 1, `without ${missing.join(', ') || 'none'}, ${clocks.join(' ')}`);
        check(`${columns} by ${rows}: and each says how it got there`, ['$ yourprogram', '$ ssh -t host', '\u2039 \u203a  localhos', 'yourprogram \u00d7'].every(mark => read.some(row => row.includes(mark))));
    }
}

// The foot of the page has room in every window: each place it names is there once, one under or beside another, and whose it
// is under them all; in a low one its words give way first.
for (const [columns, rows] of [[45, 40], [48, 57], [53, 57], [55, 24], [100, 30], [144, 40], [144, 56], [256, 88]]) {
    const {frame: {cells}} = await at(places.at(-1), columns, rows), read = Array.from({length: rows}, (_, y) => line(cells, columns, y));
    const ways = story.ways.filter(way => ['FROM_SITE', 'FROM_BOOKS', 'FROM_SOURCE'].includes(way.from)), on = ways.map(way => read.findLastIndex(row => row.includes(way.label)));
    const whose = read.findLastIndex(row => row.includes('Damien Heiser'));
    check(`${columns} by ${rows}: the foot of the page names every place, and whose it is`, on.every(y => y > 2 && y < whose) && on.every((y, i) => i % 3 === 0 || y > on[i - 1]), `rows ${on.join(' ')} and ${whose}`);
}

// The doors are all there from the narrowest phone up.
for (const columns of [45, 48, 55, 90, 144]) {
    const app = await start('front'), {cells} = app.frame(2e6, columns, 62);
    const row = line(cells, columns, 1);
    check(`${columns} columns: the name and the four doors are on the top line`, /A ?R ?G ?A ?N ?D.*gallery.*stage.*docs.*source/.test(row), row.trim());
}

// What a picture of each exhibit costs at the size it hangs, at its own pace and at the display's.
for (const id of EXHIBITS) for (const pace of ['its own', "the display's"]) {
    const app = await start('play', [id], pace === 'its own' ? {} : {ARGAND_KIT_PACE: 'display'});
    let t = 0, pictures = 0, cells = 0;
    for (let i = 0; i < 60; i++, t += 1e6 / 60) { day.ms = t / 1e3; app.change(t, 154, 43); }
    const before = process.cpuUsage();
    for (let i = 0; i < 120; i++, t += 1e6 / 60) { day.ms = t / 1e3; const change = app.change(t, 154, 43); if (change) { pictures++; cells += change.words.length / 4; } }
    const spent = process.cpuUsage(before), ms = (spent.user + spent.system) / 1000;
    console.log(`     ${id}, at ${pace} pace: ${pictures / 2} of 60 pictures a second, ${Math.round(cells / Math.max(1, pictures))} of ${154 * 43} cells in each, ${(ms / Math.max(1, pictures)).toFixed(1)} processor milliseconds each`);
}
process.exit(failed ? 1 : 0);

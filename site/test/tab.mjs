// Tab on the site, in headless Chrome against the built site: it comes into a program from the page, goes through what can
// be clicked there, and leaves on the other side; Shift+Tab the same way back; Enter presses what it is on. The page never
// holds the keyboard. The program itself says what Tab is on (host.mjs, App.stop).
//   node site/test/tab.mjs DIST_DIR [--pictures DIR]
// It serves DIST_DIR itself on a free local port. Exits 1 with the reasons when a check fails.
import {readFileSync, statSync} from 'node:fs';
import {createServer} from 'node:http';
import {extname, join, normalize} from 'node:path';
import {launch, patience} from '../../tools/gallery/chrome.mjs';

const dist = process.argv[2] ?? 'dist-site', pictures = process.argv.indexOf('--pictures') < 0 ? null : process.argv[process.argv.indexOf('--pictures') + 1];
const types = {'.html': 'text/html', '.js': 'text/javascript', '.mjs': 'text/javascript', '.css': 'text/css', '.wasm': 'application/wasm',
               '.json': 'application/json', '.png': 'image/png', '.svg': 'image/svg+xml', '.woff2': 'font/woff2'};
const server = createServer((request, response) => {
    const path = decodeURIComponent(new URL(request.url, 'http://local').pathname);
    let file = join(dist, normalize(path).replace(/^(\.\.[\/\\])+/, ''));
    try {
        if (statSync(file).isDirectory()) file = join(file, 'index.html');
        response.writeHead(200, {'content-type': types[extname(file)] ?? 'application/octet-stream'});
        response.end(readFileSync(file));
    } catch { response.writeHead(404); response.end(); }
});
await new Promise(resolve => server.listen(0, '127.0.0.1', resolve));
const base = `http://127.0.0.1:${server.address().port}/`;
const wait = ms => new Promise(r => setTimeout(r, ms * patience()));
const failures = [];
const expect = (condition, message) => { console.log(`${condition ? 'ok  ' : 'FAIL'} ${message}`); if (!condition) failures.push(message); };
const browser = await launch({width: 1280, height: 900, scale: 1});

// What Argand Stage's own number for the tabs over the details is: it moves when a kind of thing is added before it.
const kinds = [.../enum \{ (HIT_SHELF\b[^}]*)\}/.exec(readFileSync(new URL('../../apps/studio/studio.c', import.meta.url), 'utf8'))[1].replace(/\/\*[^]*?\*\//g, '').matchAll(/\bHIT_\w+/g)].map(found => found[0]);
const BAR_TAB = kinds.indexOf('HIT_BAR_TAB') + 1;

const STAGE = `document.querySelector('.stage')?.stage`;
const press = async (page, key, code, windowsVirtualKeyCode, modifiers = 0) => {
    await page.key('rawKeyDown', {key, code, windowsVirtualKeyCode, modifiers});
    await page.key('keyUp', {key, code, windowsVirtualKeyCode, modifiers});
};
const tab = (page, back) => press(page, 'Tab', 'Tab', 9, back ? 8 : 0);
// Where the keyboard is: 'before' or 'after' the program (two buttons put there), what Tab is on in it, or '' for neither yet.
const where = page => page.evaluate(`(() => { const s = ${STAGE}, on = document.activeElement;
    if (on?.dataset.end) return on.dataset.end;
    if (on !== s.canvas) return 'elsewhere: ' + (on?.outerHTML ?? '').slice(0, 80);
    const at = s.app.stop; return at ? [at.section, at.id, at.data].join() : ''; })()`);
// Where one press took it. A front that scrolls there first needs a moment.
async function step(page, back = false) {
    const was = await where(page);
    await tab(page, back);
    for (let i = 0; i < 60; i++) {
        const now = await where(page);
        if (now && now !== was) return now;
        await wait(50);
    }
    return where(page);
}
async function open(path, ready) {
    const page = await browser.page('about:blank', {width: 1280, height: 900});
    await page.call('Page.navigate', {url: base + path});
    await page.waitFor(`${STAGE}?.${ready}`, 90000);
    await wait(500);
    await page.evaluate(`(() => { const c = ${STAGE}.canvas; for (const end of ['before', 'after']) { const b = document.createElement('button');
        b.dataset.end = end; b.textContent = end; b.style.cssText = 'position:fixed;top:0;left:0;width:9px;height:9px;opacity:.01'; end === 'before' ? c.before(b) : (c.nextElementSibling ?? c).after(b); } })()`);
    return page;
}
const stand = (page, end) => page.evaluate(`document.querySelector('[data-end=${end}]').focus({preventScroll: true})`);
const errorsOf = page => page.logs.filter(line => /^(exception|error)/.test(line));

// In at one side, through everything, out at the other: what it was on.
async function through(page, back, most) {
    await stand(page, back ? 'after' : 'before');
    const seen = [];
    for (let i = 0; i < most; i++) {
        const now = await step(page, back);
        if (now === (back ? 'before' : 'after')) return {seen, out: true};
        seen.push(now);
        if (!/^-?\d+,/.test(now)) break;
    }
    return {seen, out: false};
}
async function both(page, name, most, least) {
    const there = await through(page, false, most), back = await through(page, true, most);
    expect(there.out, `${name}: Tab goes in, through ${there.seen.length} things and out into the page${there.out ? '' : `; the last were ${there.seen.slice(-3).join(' / ')}`}`);
    expect(back.out, `${name}: Shift+Tab goes in from the other side, through ${back.seen.length} and out${back.out ? '' : `; the last were ${back.seen.slice(-3).join(' / ')}`}`);
    expect(there.seen.length >= least && new Set(there.seen).size === there.seen.length, `${name}: each of them once, at least ${least}`);
    const missed = there.seen.filter(one => !back.seen.includes(one)), more = back.seen.filter(one => !there.seen.includes(one));
    expect(!missed.length && !more.length && back.seen.join(' ') === [...there.seen].reverse().join(' '), `${name}: the way back is the way there${missed.length + more.length ? `: not ${missed.join(' ')}; more ${more.join(' ')}` : ''}`);
}

try {
    // ---- the front page ----
    let page = await open('', `at > 1000 && ${STAGE}.pictures > 0`);
    await stand(page, 'before');
    const first = await step(page);
    expect(/^\d+,/.test(first) && await page.evaluate(`${STAGE}.canvas.classList.contains('entered')`), `the front: Tab from the page is on its first thing at once: ${first}`);
    if (pictures) await page.screenshot(join(pictures, 'tab-front.png'));
    await both(page, 'the front', 220, 60);

    // Escape, where nothing has a use for it, and then Tab leaves from the middle.
    await stand(page, 'before');
    await step(page); await step(page);
    await press(page, 'Escape', 'Escape', 27);
    await tab(page);
    await wait(100);
    expect(await where(page) === 'after', 'the front: Escape and then Tab leaves from anywhere');

    // As one step of the page.
    await page.evaluate(`(stage => { stage.options.tab = false; })(${STAGE})`);
    await stand(page, 'before');
    await tab(page);
    expect(await where(page) === '', 'data-tab="off": Tab comes to the program as a whole');
    await tab(page);
    expect(await where(page) === 'after', 'data-tab="off": and the next one is past it');
    await page.evaluate(`(stage => { stage.options.tab = true; })(${STAGE})`);

    // A program that hangs on the front is opened with Enter; Tab then goes through that one, and after it on through the front.
    await stand(page, 'before');
    let hung = null;
    for (let i = 0; i < 60 && !hung; i++) {
        await step(page);
        hung = await page.evaluate(`(() => { const s = ${STAGE}, m = s.middle, at = s.app.stop, r = m?.running; if (!at || !r?.frames) return null;
            const {pixel} = s.grid(), unit = s.grid().unit ?? 1; return at.columns > 20 && at.rows > 8 ? r.id : null; })()`);
    }
    expect(!!hung, `Tab comes to a program that hangs there: ${hung}`);
    if (hung) {
        const on = await where(page);
        await press(page, 'Enter', 'Enter', 13);
        expect(await page.waitFor(`${STAGE}.played === true`, 15000).then(() => true, () => false), `Enter plays ${hung}`);
        let presses = 0;
        for (; presses < 80 && await page.evaluate(`${STAGE}.played`); presses++) { await tab(page); await wait(150); }
        expect(presses > 0 && presses < 80, `after ${presses} presses of Tab in ${hung} the keys are the front's again`);
        await wait(600);
        const next = await where(page);
        expect(next && next !== on, `and Tab is on what follows: ${on} then ${next}`);
    }
    expect(!errorsOf(page).length, `the front: no errors: ${errorsOf(page).slice(0, 3).join(' | ')}`);
    await page.close?.();

    // A door: Enter on it goes where a click does.
    page = await open('', `at > 1000 && ${STAGE}.pictures > 0`);
    await stand(page, 'before');
    await step(page); await step(page);
    await press(page, 'Enter', 'Enter', 13);
    expect(await page.waitFor(`location.pathname !== '/'`, 20000).then(() => true, () => false), `Enter on a door of the front opens it: ${await page.evaluate('location.pathname')}`);
    await page.close?.();

    // ---- the Gallery and Argand Stage, whose keys are the page's ----
    page = await open('gallery/', 'app?.shown');
    await wait(2500);
    await both(page, 'the Gallery', 80, 15);
    if (pictures) { await stand(page, 'before'); await step(page); await step(page); await wait(600); await page.screenshot(join(pictures, 'tab-gallery.png')); }
    expect(!errorsOf(page).length, `the Gallery: no errors: ${errorsOf(page).slice(0, 3).join(' | ')}`);
    await page.close?.();
    page = await open('stage/', 'app?.shown');
    await wait(1500);
    // It opens on the details of an empty screen. BUILD is the first tab over them (studio.c, HIT_BAR_TAB); Enter on it brings
    // the shelf, whose rows are gone through too.
    await both(page, 'Argand Stage', 400, 20);
    await stand(page, 'before');
    let on = '';
    for (let i = 0; i < 40 && !on.endsWith(`,${BAR_TAB},0`); i++) on = await step(page);
    expect(BAR_TAB > 0 && on.endsWith(`,${BAR_TAB},0`), `Argand Stage: Tab comes to BUILD, ${BAR_TAB},0 (${on})`);
    await press(page, 'Enter', 'Enter', 13);
    await wait(800);
    await both(page, 'Argand Stage, BUILD', 400, 60);
    if (pictures) { await stand(page, 'before'); for (let i = 0; i < 4; i++) await step(page); await page.screenshot(join(pictures, 'tab-stage.png')); }
    expect(!errorsOf(page).length, `Argand Stage: no errors: ${errorsOf(page).slice(0, 3).join(' | ')}`);
} catch (error) {
    failures.push(String(error));
    console.error(error);
} finally {
    await browser.close();
    server.close();
}
if (failures.length) { console.error(`${failures.length} failed`); process.exit(1); }
console.log('Tab goes in, through and out');

// Links and copying on the site, in headless Chrome against the built site: a link in a component's picture shows where it
// leads and opens there, text goes to the browser's clipboard and comes back from it, and on the front page the exhibit a
// visitor plays has the clipboard and the others do not.
//   node site/test/links-and-copy.mjs DIST_DIR [--pictures DIR]
// It serves DIST_DIR itself on a free local port. The computer's clipboard is never touched: the page's calls to it are
// replaced, and what they would have been given is checked. Exits 1 with the reasons when a check fails.
import {readFileSync, statSync} from 'node:fs';
import {createServer} from 'node:http';
import {extname, join, normalize} from 'node:path';
import {launch, patience} from '../../tools/gallery/chrome.mjs';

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
const base = `http://127.0.0.1:${server.address().port}/`, wait = ms => new Promise(r => setTimeout(r, ms * patience()));
const failures = [];
const expect = (condition, message) => { console.log(`${condition ? 'ok  ' : 'FAIL'} ${message}`); if (!condition) failures.push(message); };

// What stands in for the browser: links are noted and not followed, and the clipboard is the page's own.
const standIn = `(() => { window.opened = []; window.given = [];
    HTMLAnchorElement.prototype.click = function () { opened.push([this.href, this.target, this.rel].join(' ')); };
    navigator.clipboard.writeText = async text => { given.push(text); };
    navigator.clipboard.write = async items => { for (const item of items) given.push(await (await item.getType('text/plain')).text()); };
    document.execCommand = () => false;
    // The browser's event for copy, cut or paste, after its key: true when the page took it.
    window.chord = (kind, text = '') => { const field = document.activeElement.matches('textarea') ? document.activeElement : [...document.querySelectorAll('.stage textarea')][0];
        const mac = /Mac/.test(navigator.platform), data = new DataTransfer();
        if (text) data.setData('text/plain', text);
        field.dispatchEvent(new KeyboardEvent('keydown', {key: {copy: 'c', cut: 'x', paste: 'v'}[kind], ctrlKey: !mac, metaKey: mac, bubbles: true, cancelable: true}));
        const event = new ClipboardEvent(kind, {clipboardData: data, bubbles: true, cancelable: true});
        field.dispatchEvent(event);
        if (kind !== 'paste' && data.getData('text/plain')) given.push(data.getData('text/plain'));
        return event.defaultPrevented; }; })()`;
const browser = await launch({width: 1280, height: 1000, scale: 1});
const open = async path => {
    const page = await browser.page('about:blank', {width: 1280, height: 1000});
    await page.call('Page.addScriptToEvaluateOnNewDocument', {source: standIn});
    await page.call('Page.navigate', {url: base + path});
    return page;
};
const errorsOf = page => page.logs.filter(line => /^(exception|error)/.test(line));
const click = async (page, {x, y}) => { await page.mouse('mouseMoved', x, y, {button: 'none'}); await page.mouse('mousePressed', x, y); await page.mouse('mouseReleased', x, y); };
const given = page => page.evaluate('given.splice(0)');

try {
    // A component's page: the link among the looks of the label.
    let page = await open('docs/label/#link');
    await page.waitFor(`document.querySelector('[data-component] .stage canvas')?.getBoundingClientRect().width > 100`, 60000);
    await page.evaluate(`document.querySelector('[data-component] .stage canvas').scrollIntoView({block: 'center'})`);
    await wait(1500);
    // Every place of a canvas with the pointer on it, half a cell apart, until the page says that one leads somewhere.
    const place = await page.evaluate(`(() => { const c = document.querySelector('[data-component] .stage canvas'), r = c.getBoundingClientRect();
        for (let y = r.top + 2; y < r.bottom; y += 6) for (let x = r.left + 2; x < r.right; x += 4) {
            c.dispatchEvent(new PointerEvent('pointermove', {clientX: x, clientY: y, pointerId: 1, bubbles: true}));
            if (c.title) return {x: x + 6, y: y + 4, title: c.title, cursor: c.style.cursor}; }
        return null; })()`);
    expect(place?.title === 'https://arf.io' && place.cursor === 'pointer', `the linked words say where they lead: ${JSON.stringify(place)}`);
    if (place) {
        await click(page, place);
        const opened = await page.evaluate('opened.splice(0)');
        expect(opened.join() === 'https://arf.io/ _blank noopener noreferrer', `a click opens it beside the page: ${opened.join()}`);
        if (pictures) await page.screenshot(join(pictures, 'page-link.png'));
    }
    expect(!errorsOf(page).length, `no errors on the label's page: ${errorsOf(page).join(' | ')}`);
    await page.close();

    // The front page: Prompts, played where it hangs.
    const STAGE = `document.querySelector('.story .stage')?.stage`;
    page = await open('');
    await page.waitFor(`${STAGE}?.at > 1000 && ${STAGE}.pictures > 0`, 90000);
    const {storyOf} = await import('../pages.mjs');
    const stops = storyOf(readFileSync(new URL('../../apps/front/story.h', import.meta.url), 'utf8')).stops, stop = stops.findIndex(s => s.piece === 'prompts');
    await page.evaluate(`document.querySelector('.story canvas').focus({preventScroll: true})`);
    const press = async (key, code, number, modifiers = 0) => { for (const type of ['rawKeyDown', 'keyUp']) await page.key(type, {key, code, windowsVirtualKeyCode: number, modifiers}); };
    const still = async () => { for (let was = -1, n = 0; n < 5; await wait(100)) { const now = await page.evaluate('scrollY'); n = now === was ? n + 1 : 0; was = now; } };
    for (let i = 0; i < stop; i++) { await press('ArrowDown', 'ArrowDown', 40); await still(); }
    await page.waitFor(`${STAGE}.middle?.running.id === 'prompts' && ${STAGE}.middle.running.frames > 2`, 60000);
    await wait(900);
    // The same keys that copy its text below, while nobody plays it yet.
    await press('a', 'KeyA', 65, 2); await wait(200); await page.evaluate(`chord('copy')`); await wait(500);
    expect(!(await given(page)).length, 'nothing is copied from an exhibit that only plays by itself');
    const at = await page.evaluate(`(() => { const s = ${STAGE}, m = s.middle, {pixel} = s.grid(), {columns, rows, width} = m.running.grid;
        return {x: (m.x + columns * width / 2) / pixel, y: (m.y + rows * width) / pixel}; })()`);
    await click(page, at);
    expect(await page.waitFor(`${STAGE}.played === true`, 15000).then(() => true, () => false), 'a click plays it');
    // Its first prompt has the focus: two lines of the visitor's own, all of it selected and copied, then cut.
    expect(await page.evaluate(`chord('paste', 'a word\\nof mine')`), 'a paste goes to the exhibit');
    await wait(600);
    const whole = async kind => {
        await press('a', 'KeyA', 65, 2);
        await wait(200);
        await page.evaluate(`chord('${kind}')`);
        await page.waitFor('given.length > 0', 10000).catch(() => null);
        return given(page);
    };
    const copied = await whole('copy');
    expect(copied.length === 1 && copied[0].endsWith('a word\nof mine'), `a copy gives the browser what is selected, both lines of it: ${JSON.stringify(copied)}`);
    if (pictures) await page.screenshot(join(pictures, 'page-front-copied.png'));
    const cut = await whole('cut');
    expect(cut.join() === copied.join(), `a cut gives it once more: ${JSON.stringify(cut)}`);
    await page.evaluate(`chord('copy')`);
    await wait(900);
    expect(!(await given(page)).length, 'and with nothing left to copy the clipboard stays as it is');
    expect(!errorsOf(page).length, `no errors on the front page: ${errorsOf(page).join(' | ')}`);
    await page.close();
} catch (error) {
    failures.push(error.stack);
} finally {
    await browser.close();
    server.close();
}
if (failures.length) { console.error(`links-and-copy: ${failures.length} failed\n${failures.join('\n')}`); process.exit(1); }
console.log('links and copying on the site: all as it should be');

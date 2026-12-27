// What a finger can press, in headless Chrome against the built site, in windows as wide as a telephone: every link, button
// and choice that is seen is at least 24 by 24 pixels, and each entry of a menu 44 high. A link inside a sentence is as high
// as its line.
//   node site/test/touch.mjs DIST_DIR
// It serves DIST_DIR itself on a free local port. Exits 1 with the reasons when a check fails.
import {existsSync, readFileSync, statSync} from 'node:fs';
import {createServer} from 'node:http';
import {extname, join, normalize} from 'node:path';
import {launch} from '../../tools/gallery/chrome.mjs';

const dist = process.argv[2] ?? 'dist-site';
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
const expect = (right, message) => { console.log(`${right ? 'ok  ' : 'FAIL'} ${message}`); if (!right) failed++; };

const LEAST = 24, MENU = 44, MENUS = '.topbar nav a, footer.site nav a, .said nav a, .dx-nav a, .dx-nav summary, .dx-menu';
// Everything that is seen and too small, as [what it says, width, height, the least it should be].
const small = `(() => {
    const menus = new Set(document.querySelectorAll(${JSON.stringify(MENUS)})), found = [];
    let seen = 0;
    for (const e of document.querySelectorAll('a[href], button, select, input, summary, textarea, [role=button], [role=tab]')) {
        const r = e.getBoundingClientRect(), style = getComputedStyle(e);
        if (r.width < 2 || r.height < 2 || r.right <= 0 || r.left >= innerWidth || e.disabled || !e.checkVisibility({opacityProperty: true, visibilityProperty: true}) || e.closest('.sr-only, .told .said, .told footer.site')) continue;
        // In a sentence: there are words beside it in the same block.
        const block = e.parentElement.closest('p, li, td, th, dd, dt, h1, h2, h3, h4, h5, h6, figcaption, blockquote');
        if (style.display === 'inline' && !menus.has(e) && block && block.textContent.trim().length > e.textContent.trim().length + 2) continue;
        // A field inside its label is pressed anywhere on the label.
        const label = e.matches('input') && e.closest('label'), box = label ? label.getBoundingClientRect() : r;
        seen++;
        const least = menus.has(e) ? ${MENU} : ${LEAST};
        if (box.height < least - 0.5 || box.width < ${LEAST} - 0.5) found.push([(e.getAttribute('aria-label') || e.textContent || e.id || e.className).trim().replace(/\\s+/g, ' ').slice(0, 24) + ' <' + e.tagName.toLowerCase() + (e.className ? '.' + String(e.className).split(' ')[0] : '') + '>', Math.round(box.width), Math.round(box.height * 10) / 10, least]);
    }
    return JSON.stringify({seen, found});
})()`;

for (const width of [360, 390]) {
    const browser = await launch({width: 600, height: 844, scale: 2});
    try {
        const page = await browser.page('about:blank', {width, height: 844});
        await page.call('Emulation.setDeviceMetricsOverride', {width, height: 844, deviceScaleFactor: 2, mobile: true});
        await page.call('Emulation.setTouchEmulationEnabled', {enabled: true, maxTouchPoints: 1});
        // With its script the front page draws what is pressed, in cells: front-end.mjs and phone.mjs press those.
        const look = async (name, before, drawn = false) => {
            if (before) { await page.evaluate(before); await new Promise(done => setTimeout(done, 400)); }
            const {seen, found} = JSON.parse(await page.evaluate(small));
            expect((seen > 0 || drawn) && !found.length, `${width} px, ${name}: ${seen} to press${found.length ? `, ${found.length} too small: ${found.slice(0, 12).map(([what, w, h, least]) => `${what} ${w} by ${h}, not ${least}`).join('; ')}` : ''}`);
            const wide = await page.evaluate('document.documentElement.scrollWidth');
            expect(wide <= width, `${width} px, ${name}: the page is no wider than the window${wide > width ? ` (${wide})` : ''}`);
        };
        for (const path of ['', 'gallery/', 'stage/', 'studio/', '404.html', 'docs/', 'docs/quickstart/', 'docs/components/', 'docs/catalogue/', 'docs/bar-chart/', 'docs/terminal/', 'docs/license/']) {
            const file = join(dist, path);
            if (!existsSync(file)) { console.log(`     ${path}: not in this build`); continue; }
            await page.call('Page.navigate', {url: base + path});
            await page.waitFor(`document.readyState === 'complete' && document.body`, 60000);
            await new Promise(done => setTimeout(done, 600));
            await look(path || 'the front page', null, !path);
            if (path === 'docs/') { await look('docs/, its menu open', `document.querySelector('.dx-menu')?.click()`); }
        }
        // Without its script the front page is a page to read, with a menu and a foot of its own.
        await page.call('Emulation.setScriptExecutionDisabled', {value: true});
        await page.call('Page.navigate', {url: base});
        await new Promise(done => setTimeout(done, 1500));
        await page.call('Emulation.setScriptExecutionDisabled', {value: false});
        await look('the front page without its script');
    } finally { await browser.close(); }
}
server.close();
process.exit(failed ? 1 : 0);

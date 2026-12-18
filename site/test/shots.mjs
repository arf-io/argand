// Screenshot the built site in headless Chrome.
//   node site/test/shots.mjs OUT_DIR [BASE_URL]
// Serve dist-site first (python3 -m http.server -d dist-site 8765).
import {mkdirSync} from 'node:fs';
import {join} from 'node:path';
import {launch} from '../../tools/gallery/chrome.mjs';

const out = process.argv[2] ?? 'shots';
const base = process.argv[3] ?? 'http://127.0.0.1:8765/';
mkdirSync(out, {recursive: true});
const wait = ms => new Promise(r => setTimeout(r, ms));
const browser = await launch({width: 1500, height: 900, scale: 1});
const problems = [];
async function shot(name, path, {width = 1500, height = 900, settle = 5000, scroll = null, act = null} = {}) {
    const page = await browser.page('about:blank', {width, height});
    await page.call('Page.navigate', {url: base + path});
    await wait(1200);
    if (scroll) {
        // The page may still be loading after the fixed wait: wait for the element, up to ten seconds.
        for (let tries = 0; tries < 50 && !(await page.evaluate(`!!document.querySelector(${JSON.stringify(scroll)})`)); tries++) await wait(200);
        await page.evaluate(`document.querySelector(${JSON.stringify(scroll)}).scrollIntoView({block: 'center'})`);
    }
    await wait(settle);
    if (act) await act(page);
    await page.screenshot(join(out, `${name}.png`));
    const states = await page.evaluate(`JSON.stringify([...document.querySelectorAll('.stage')].map(s => [s.dataset.app, s.dataset.state ?? 'idle']))`);
    const bad = page.logs.filter(l => /^(exception|error)/.test(l) || / 404 /.test(l));
    console.log(`${name}: stages ${states}${bad.length ? `  PROBLEMS ${bad.join(' | ')}` : ''}`);
    problems.push(...bad.map(b => `${name}: ${b}`));
    await page.close();
}
const only = process.argv[4]?.split(',');
const want = n => !only || only.includes(n);
if (want('home')) await shot('home', '');
// The front's stops, where the page scrolls to each.
for (const id of ['pictures', 'programs', 'shaders', 'motion', 'studio', 'languages', 'build'])
    if (want(`home-${id}`)) await shot(`home-${id}`, '', {scroll: `#${id}`, settle: 6000});
if (want('home-phone')) await shot('home-phone', '', {width: 390, height: 844, settle: 6000});
if (want('gallery')) await shot('gallery', 'gallery/');
if (want('gallery-orrery')) await shot('gallery-orrery', 'gallery/#orrery', {settle: 5000});
// Each exhibit added after the first four, opened at its own address.
for (const id of ['prompts', 'oblique', 'palettes', 'ramps', 'radio', 'writing', 'tidewatch'])
    if (want(`gallery-${id}`)) await shot(`gallery-${id}`, `gallery/#${id}`, {settle: 6000});
if (want('studio')) await shot('studio', 'stage/');
// The component packs, opened with p over the web Argand Stage: the sheet lists them and previews the first.
if (want('studio-packs')) await shot('studio-packs', 'stage/', {act: async page => {
    await page.mouse('mousePressed', 700, 450);
    await page.mouse('mouseReleased', 700, 450);
    await wait(300);
    await page.key('keyDown', {key: 'p', code: 'KeyP', text: 'p', windowsVirtualKeyCode: 80});
    await page.key('keyUp', {key: 'p', code: 'KeyP', windowsVirtualKeyCode: 80});
    await wait(2500);
}});
if (want('docs')) await shot('docs', 'docs/', {settle: 600});
if (want('docs-scene')) await shot('docs-scene', 'docs/scene/', {settle: 600});
if (want('docs-areas')) await shot('docs-areas', 'docs/areas/', {settle: 1200});
if (want('docs-assets')) await shot('docs-assets', 'docs/assets/', {settle: 1200});
if (want('catalogue')) await shot('catalogue', 'catalogue/', {settle: 5000});
await browser.close();
if (problems.length) { console.log(problems.join('\n')); process.exitCode = 1; }

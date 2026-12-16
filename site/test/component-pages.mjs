// The documentation of a built site: every component has a page where it runs, with the code that draws it; every look is a
// screen the SDK takes and draws; and no page holds a recording, or points at a file that is not there.
//
//     node site/test/component-pages.mjs [dist-site]
//
// The looks are played as the page plays them: by the site's WebAssembly, in its host module.
import assert from 'node:assert/strict';
import {existsSync, readFileSync, readdirSync} from 'node:fs';
import {dirname, join, resolve} from 'node:path';
import {fileURLToPath, pathToFileURL} from 'node:url';

const site = resolve(process.argv[2] ?? fileURLToPath(new URL('../../dist-site', import.meta.url))), docs = join(site, 'docs');
const {App} = await import(pathToFileURL(join(site, 'js', 'host.mjs')).href), {Files} = await import(pathToFileURL(join(site, 'js', 'files.mjs')).href);
const shelf = JSON.parse(readFileSync(new URL('../../packs/components.json', import.meta.url), 'utf8')).components;
const play = await WebAssembly.compile(readFileSync(join(site, 'wasm', 'play.wasm')));
const wrong = [];
const check = async (name, what) => { try { await what(); } catch (error) { wrong.push(`${name}: ${error.message.split('\n')[0]}`); } };

// What a screen draws at half a second, at one and a half, and at four.
async function pictures(look) {
    let said = '';
    const files = new Files();
    files.set('/scene.json', JSON.stringify({title: look.title ?? look.name, size: [look.columns, look.rows], steps: look.steps}));
    try {
        const app = await App.start(play, {args: ['/scene.json'], files, log: (fd, line) => { said += line; }}), kept = [];
        for (let i = 0; i <= 40; i++) {
            const {cells} = app.frame(i * 1e5, look.columns, look.rows);
            if ([5, 15, 40].includes(i)) kept.push([...cells].reduce((all, v, k) => { if (k % 4 < 3) all[k >> 2] = `${all[k >> 2] ?? ''} ${v}`; return all; }, []));
        }
        return {kept, said};
    } catch (error) { throw new Error(`${error.message} ${said}`); }
}

let looks = 0, moving = 0;
const folders = readdirSync(docs, {withFileTypes: true}).filter(d => d.isDirectory()).map(d => d.name);
const running = folders.filter(slug => existsSync(join(docs, slug, 'looks.json')));
await check('the components', () => assert.equal(running.length, shelf.length, `${running.length} pages run one of the ${shelf.length} components`));
for (const slug of running) {
    const html = readFileSync(join(docs, slug, 'index.html'), 'utf8'), all = JSON.parse(readFileSync(join(docs, slug, 'looks.json'), 'utf8')).looks;
    await check(slug, () => assert.match(html, /data-component="looks\.json"/));
    for (const id of ['json', 'c', 'rust', 'go', 'python', 'typescript']) await check(`${slug}, ${id}`, () => assert.match(html, new RegExp(`data-code="${id}"[\\s\\S]{0,200}<code class="language-${id}">[\\s\\S]{80}`)));
    for (const look of all) {
        looks++;
        await check(`${slug}/${look.slug}`, async () => {
            const {kept, said} = await pictures(look);
            assert.equal(said, '', said);
            assert.equal(kept[1].length, look.columns * look.rows);
            // A screen of one kind of cell alone shows nothing.
            assert.ok(kept.some(shown => new Set(shown).size > 1), 'it draws nothing');
            if (kept[0].join() !== kept[1].join() || kept[1].join() !== kept[2].join()) moving++;
        });
    }
}
// Every page: nothing recorded, and every file it names is in the site.
for (const slug of ['', ...folders]) {
    const file = join(docs, slug, 'index.html');
    if (!existsSync(file)) continue;
    const html = readFileSync(file, 'utf8'), name = `docs/${slug}`;
    await check(name, () => assert.ok(!/<(video|source)\b|<img\b[^>]*\.(apng|gif|webp|mp4|png)/i.test(html), 'it holds a recording'));
    for (const [, path] of html.matchAll(/\sdata-(?:looks|scene|component)="([^"]+)"/g)) await check(name, () => assert.ok(existsSync(join(dirname(file), path)), `${path} is not in the site`));
}
console.log(`${running.length} components, ${looks} looks: ${looks - wrong.length} of them drawn, ${moving} move; ${folders.length} pages`);
if (wrong.length) { console.error(wrong.join('\n')); process.exit(1); }

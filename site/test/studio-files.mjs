// The web Argand Stage's files, in headless Chrome against the built site.
//   node site/test/studio-files.mjs DIST_DIR [OUT_DIR]
// It serves DIST_DIR itself on a free local port, with /mirror/ standing in
// for GitHub's raw file host, so no check reaches the network.
//
// export: Ctrl+E writes the scene document and a program in each of C, Rust,
// Go, Python and TypeScript; they download at once as one zip, which one row
// of the page's tray says. The row can be closed.
import {mkdirSync, readFileSync, statSync} from 'node:fs';
import {createServer} from 'node:http';
import {extname, join, normalize} from 'node:path';
import {launch, patience} from '../../tools/gallery/chrome.mjs';
import {unzip} from './unzip.mjs';

const dist = process.argv[2] ?? 'dist-site';
const out = process.argv[3] ?? 'studio-files';

// A TheDraw font made here: a colour font drawing A and B (tests/consumer/tdf.c's format).
function tdfFont(name) {
    const glyphs = [['A', [2, 2, 0xDB, 0x1E, 0xDF, 0x1E, 13, 0xDB, 0x1B, 0xDB, 0x1B, 0]], ['B', [2, 2, 0xDB, 0x1C, 0xDC, 0x1C, 13, 0xDB, 0x1D, 0xDF, 0x1D, 0]]];
    const offsets = new Array(94).fill(0xFFFF), block = [];
    for (const [ch, stream] of glyphs) { offsets[ch.charCodeAt(0) - 33] = block.length; block.push(...stream); }
    const head = [0x55, 0xAA, 0x00, 0xFF, name.length, ...[...name.padEnd(12, '\0')].map(c => c.charCodeAt(0)), 0, 0, 0, 0, 2, 1, block.length & 255, block.length >> 8];
    return Uint8Array.from([0x13, ...[...'TheDraw FONTS file'].map(c => c.charCodeAt(0)), 0x1A, ...head,
        ...offsets.flatMap(o => [o & 255, o >> 8]), ...block]);
}
const mirrored = {'/mirror/fonts/fraktur.tdf': tdfFont('Fraktur')};
const requests = [];
const types = {'.html': 'text/html', '.js': 'text/javascript', '.mjs': 'text/javascript', '.css': 'text/css', '.wasm': 'application/wasm',
               '.json': 'application/json', '.png': 'image/png', '.svg': 'image/svg+xml', '.woff2': 'font/woff2'};
const server = createServer((request, response) => {
    const path = decodeURIComponent(new URL(request.url, 'http://local').pathname);
    requests.push(path);
    if (mirrored[path]) { response.writeHead(200, {'content-type': 'application/octet-stream'}); response.end(mirrored[path]); return; }
    if (path.startsWith('/mirror/')) { response.writeHead(404); response.end(); return; }
    let file = join(dist, normalize(path).replace(/^(\.\.[\/\\])+/, ''));
    try { if (statSync(file).isDirectory()) file = join(file, 'index.html'); response.writeHead(200, {'content-type': types[extname(file)] ?? 'application/octet-stream'}); response.end(readFileSync(file)); }
    catch { response.writeHead(404); response.end(); }
});
await new Promise(resolve => server.listen(0, '127.0.0.1', resolve));
const base = `http://127.0.0.1:${server.address().port}/`;
mkdirSync(out, {recursive: true});
// The pauses are for a free machine; on an overcommitted one the page needs that much longer (see patience()).
const wait = ms => new Promise(r => setTimeout(r, ms * patience()));
const failures = [];
const expect = (condition, message) => { if (!condition) failures.push(message); };

// Keep the frames the page draws, to read Argand Stage's text, and every line its bottom row has shown. What the
// Argand Stage says there about the last thing it did stays six seconds; a pause stretched for a loaded machine
// outlasts that, so a check of those words reads what the row has said and not only what it says now.
const watch = `(() => { const app = document.querySelector('.stage').stage.app;
    if (!app.kept) { const frame = app.frame.bind(app); app.said = [];
        app.frame = (...a) => { const f = app.kept = frame(...a);
            if (f) { let line = ''; const y = f.rows - 1;
                for (let x = 0; x < f.columns; x++) { const c = f.cells[(y * f.columns + x) * 4]; line += c >= 32 ? String.fromCodePoint(c) : ' '; }
                line = line.trimEnd();
                if (line && app.said[app.said.length - 1] !== line) app.said.push(line); }
            return f; }; }
    return true; })()`;
const said = `(document.querySelector('.stage').stage.app.said ?? []).join('\\n')`;
// Whether Argand Stage shows these words, or has said them on its bottom row since the page opened.
const told = async (page, pattern, shown) => pattern.test(shown) || pattern.test(await page.evaluate(said));

const browser = await launch({width: 1500, height: 900, scale: 1});

// A clipboard of the page's own: a browser without a window writes the computer's.
const board = `(() => { let has = ''; window.copies = 0;
    const put = text => { has = text; copies++; };
    navigator.clipboard.writeText = async text => put(text);
    navigator.clipboard.write = async items => { for (const item of items) put(await (await item.getType('text/plain')).text()); };
    navigator.clipboard.readText = async () => has;
    document.execCommand = () => false;
    // What the browser does with its key for it: the key, which the page lets go by, and then the event.
    window.chord = kind => { const field = document.querySelector('.stage textarea'), mac = /Mac/.test(navigator.platform), data = new DataTransfer();
        const key = {copy: 'c', cut: 'x', paste: 'v'}[kind];
        field.focus();
        if (!field.dispatchEvent(new KeyboardEvent('keydown', {key, ctrlKey: !mac, metaKey: mac, bubbles: true, cancelable: true}))) return 'the page kept the key';
        if (kind === 'paste') data.setData('text/plain', has);
        const event = new ClipboardEvent(kind, {clipboardData: data, bubbles: true, cancelable: true});
        field.dispatchEvent(event);
        if (kind !== 'paste' && event.defaultPrevented && data.getData('text/plain')) put(data.getData('text/plain'));
        return ''; }; })()`;

async function studio(query = '', script = null) {
    const page = await browser.page('about:blank', {width: 1500, height: 900});
    await page.call('Page.addScriptToEvaluateOnNewDocument', {source: board});
    if (script) await page.call('Page.addScriptToEvaluateOnNewDocument', {source: script});
    await page.call('Page.navigate', {url: base + 'stage/' + query});
    await page.waitFor(`document.querySelector('.stage')?.dataset.state === 'running'`, 30000);
    // From its first frames: a reloaded page says what it opened before the pauses below are over.
    await page.evaluate(watch);
    await wait(1500);
    // Focus the stage.
    await page.mouse('mousePressed', 700, 450);
    await page.mouse('mouseReleased', 700, 450);
    await wait(300);
    return page;
}

async function control(page, letter) {
    const code = letter.toUpperCase().charCodeAt(0);
    await page.key('keyDown', {key: letter, code: `Key${letter.toUpperCase()}`, modifiers: 2, windowsVirtualKeyCode: code});
    await page.key('keyUp', {key: letter, code: `Key${letter.toUpperCase()}`, modifiers: 2, windowsVirtualKeyCode: code});
}

async function press(page, key, code, number, text) {
    await page.key('keyDown', {key, code, windowsVirtualKeyCode: number, ...(text ? {text} : {})});
    await page.key('keyUp', {key, code, windowsVirtualKeyCode: number});
}
const enter = page => press(page, 'Enter', 'Enter', 13), escape = page => press(page, 'Escape', 'Escape', 27);
async function type(page, words) {
    for (const c of words) await press(page, c, /[a-z]/i.test(c) ? `Key${c.toUpperCase()}` : 'Space', c.toUpperCase().charCodeAt(0), c);
}
// A click with the pointer on the last place these words are drawn whole in the rows from..to, as a person makes it:
// the press and the release apart. Whole means no letter beside them: the sky is drawn behind the bar, so what stands
// next to a button is a blank, a star or a half cell.
async function clickOn(page, words, from = 0, to = 1000) {
    const at = JSON.parse(await page.evaluate(`(() => { const stage = document.querySelector('.stage'), f = stage.stage.app.kept, box = stage.querySelector('canvas').getBoundingClientRect();
        let found = null; const want = ${JSON.stringify(words)}, letter = c => c !== undefined && /[\\w-]/.test(c);
        for (let y = ${from}; y < Math.min(f.rows, ${to}); y++) { let line = '';
            for (let x = 0; x < f.columns; x++) { const c = f.cells[(y * f.columns + x) * 4]; line += c >= 32 && c < 0x10000 ? String.fromCharCode(c) : ' '; }
            let x = line.lastIndexOf(want);
            while (x >= 0 && (letter(line[x - 1]) || letter(line[x + want.length]))) x = x ? line.lastIndexOf(want, x - 1) : -1;
            if (x >= 0) found = [x + want.length / 2, y + 0.5]; }
        return JSON.stringify(found && [box.left + found[0] * box.width / f.columns, box.top + found[1] * box.height / f.rows]); })()`) ?? 'null');
    if (!at) return false;
    await page.mouse('mousePressed', at[0], at[1]);
    await wait(120);
    await page.mouse('mouseReleased', at[0], at[1]);
    return true;
}

const pageErrors = page => page.logs.filter(l => /^(exception|error)/.test(l) || / 404 /.test(l));

// Keep what the page makes a download of, and the names of the downloads it starts.
const hold = `(() => { const make = URL.createObjectURL.bind(URL); window.held = new Map(); window.started = [];
    URL.createObjectURL = blob => { const url = make(blob); held.set(url, blob); return url; };
    addEventListener('click', event => { if (event.target.matches?.('#tray a')) started.push(event.target.download); }, true);
    return true; })()`;
const rows = async page => JSON.parse(await page.evaluate(`JSON.stringify([...document.querySelectorAll('#tray > div')].map(row =>
    ({name: row.querySelector('a').download, text: row.textContent})))`) ?? '[]');
const started = async page => JSON.parse(await page.evaluate('JSON.stringify(started)') ?? '[]');
const held = async page => Buffer.from(await page.evaluate(`new Promise(resolve => { const reader = new FileReader();
    reader.onload = () => resolve(reader.result.slice(reader.result.indexOf(',') + 1));
    reader.readAsDataURL(window.held.get(document.querySelector('#tray a').href)); })`), 'base64');

{
    const page = await studio();
    await page.evaluate(hold);
    await control(page, 'e');
    await page.waitFor(`document.querySelector('#tray a')`, 20000).catch(() => {});
    const offered = await rows(page);
    expect(offered.length === 1 && offered[0].name === 'untitled-export.zip', `export: not one zip in the tray but ${JSON.stringify(offered)}`);
    expect((await started(page)).join() === 'untitled-export.zip', `export: the downloads started were ${await started(page)}`);
    if (offered.length) {
        const files = unzip(await held(page)), names = [...files.keys()];
        for (const want of ['c/main.c', 'rust/src/main.rs', 'rust/Cargo.toml', 'go/main.go', 'go/go.mod', 'python/main.py',
                            'python/argand_app.py', 'typescript/main.ts', 'typescript/package.json', 'README.md', 'scene.json',
                            // Each program as one file with its runtime, to pass on and import again.
                            'single/untitled.c', 'single/untitled.rs', 'single/untitled.go', 'single/untitled.py', 'single/untitled.ts'])
            expect(files.get(`untitled-export/${want}`)?.length > 0, `export: no ${want} in the zip (${names.join(' ')})`);
        expect(names.every(name => name.startsWith('untitled-export/')), `export: the zip opens into more than one directory (${names.join(' ')})`);
        expect(offered[0].text.includes(`${names.length} files`), `export: the tray says "${offered[0].text}" of ${names.length} files`);
        console.log(`export: one zip of ${names.length} files`);
    }
    await page.screenshot(join(out, 'export.png'));
    // Again: the new export takes the row of the one before.
    await control(page, 'e');
    await page.waitFor('started.length === 2', 20000).catch(() => {});
    expect((await started(page)).length === 2 && (await rows(page)).length === 1, `export twice: ${JSON.stringify(await rows(page))}`);
    await page.evaluate(`document.querySelector('#tray button')?.click()`);
    expect(!(await rows(page)).length, 'export: the row does not close');
    expect(await page.evaluate(`document.activeElement === document.querySelector('.stage canvas')`), 'export: closing the row does not give the keys back to Argand Stage');
    expect(!pageErrors(page).length, `export: page errors ${pageErrors(page).join(' | ')}`);
    await page.close();
}

// models: a Wavefront OBJ file dropped on the stage, or chosen with the
// picker, becomes a Model; the screen is kept in the page's storage and the
// page opens on it again after a reload; a bad file is refused with its line;
// the page connects nowhere (its Content-Security-Policy is unchanged).
const cube = ['# a cube', 'mtllib cube.mtl', 'o Cube',
    ...[[-1, -1, -1], [-1, -1, 1], [-1, 1, -1], [-1, 1, 1], [1, -1, -1], [1, -1, 1], [1, 1, -1], [1, 1, 1]]
        .map(([x, y, z]) => `v ${x} ${y} ${z} ${(x + 1) / 2} ${(y + 1) / 2} ${(z + 1) / 2}`),
    'vt 0 0', 'vn 0 0 1', 'f -8/1/1 -7/1/1 -5/1/1 -6/1/1', 'f -4 -2 -1 -3', 'f -8 -4 -3 -7', 'f -6 -5 -1 -2', 'f -8 -6 -2 -4', 'f -7 -3 -1 -5',
].join('\r\n') + '\r\n';
const broken = 'v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\nf 1 2 9\n';

// What the frame says; the sky behind Argand Stage is upper half blocks and braille stars, read as blanks.
const screenText = `(() => { const f = document.querySelector('.stage').stage.app.kept; if (!f) return '';
    const rows = []; for (let y = 0; y < f.rows; y++) { let line = '';
        for (let x = 0; x < f.columns; x++) { const c = f.cells[(y * f.columns + x) * 4]; line += c >= 32 && c !== 0x2580 && (c < 0x2800 || c > 0x28ff) ? String.fromCodePoint(c) : ' '; }
        rows.push(line); } return rows.join('\\n'); })()`;
const drop = (name, text) => `(() => { const dt = new DataTransfer(); dt.items.add(new File([${JSON.stringify(text)}], ${JSON.stringify(name)}));
    document.querySelector('.stage').dispatchEvent(new DragEvent('drop', {dataTransfer: dt, bubbles: true, cancelable: true})); return true; })()`;
const pickBytes = (name, bytes) => `(() => { const dt = new DataTransfer(); dt.items.add(new File([new Uint8Array([${[...bytes]}])], ${JSON.stringify(name)}));
    const input = document.getElementById('model-file'); input.files = dt.files; input.dispatchEvent(new Event('change')); return true; })()`;
const pick = (name, text) => `(() => { const dt = new DataTransfer(); dt.items.add(new File([${JSON.stringify(text)}], ${JSON.stringify(name)}));
    const input = document.getElementById('model-file'); input.files = dt.files; input.dispatchEvent(new Event('change')); return true; })()`;

{
    const page = await studio();
    await page.evaluate(`(async () => { localStorage.clear(); const r = indexedDB.deleteDatabase('argand-files'); return true; })()`);
    await page.close();
}
{
    const page = await studio();
    await page.evaluate(watch);
    const csp = await page.evaluate(`document.querySelector('meta[http-equiv="Content-Security-Policy"]').content`);
    expect(/connect-src 'self'/.test(csp ?? ''), `models: the page's policy is ${csp}`);
    await wait(500);
    const before = await page.evaluate(screenText);
    // A bad file first: refused with its line, and nothing is placed for it.
    await page.evaluate(pick('broken.obj', broken));
    await wait(1500);
    let shown = await page.evaluate(screenText);
    expect(await told(page, /broken\.obj: OBJ line 5: a face names a vertex/, shown), 'models: the broken file was not refused with its line');
    expect(!/modelview1/.test(shown), 'models: a Model was left for the refused file');
    await page.screenshot(join(out, 'model-refused.png'));
    await page.evaluate(drop('cube.obj', cube));
    await wait(2500);
    shown = await page.evaluate(screenText);
    expect(await told(page, /cube\.obj: 8 vertices, 6 faces/, shown), 'models: the dropped cube was not read');
    expect(/modelview1/.test(shown), 'models: no Model on the screen after the drop');
    expect(shown !== before, 'models: the stage did not change');
    await page.screenshot(join(out, 'model-dropped.png'));
    const last = await page.evaluate(`localStorage.getItem('argand-studio-last-model')`);
    expect(last === '/models/cube.obj', `models: the file was not remembered (${last})`);
    const kept = await page.evaluate(`new Promise(resolve => { const r = indexedDB.open('argand-files', 1);
        r.onsuccess = () => { const g = r.result.transaction('files').objectStore('files').get('/models/cube.obj');
            g.onsuccess = () => resolve(g.result ? g.result.length : 0); g.onerror = () => resolve(-1); }; r.onerror = () => resolve(-2); })`);
    expect(kept === cube.length, `models: the page's storage holds ${kept} bytes of cube.obj, not ${cube.length}`);
    // Saved, the screen goes to the library in IndexedDB with its model, too large for localStorage or not.
    await control(page, 's');
    await wait(800);
    await enter(page);      /* the name it has */
    await wait(800);
    const saved = await page.evaluate(`new Promise(resolve => { const r = indexedDB.open('argand-files', 1);
        r.onsuccess = () => { const g = r.result.transaction('files').objectStore('files').get('/library/untitled.argand.json');
            g.onsuccess = () => resolve(g.result ? new TextDecoder().decode(g.result).includes('objBase64') : false); }; })`);
    expect(saved === true, 'models: the saved screen is not in the library with its model');
    const requests = page.logs.filter(l => l.startsWith('request:') && !l.includes('127.0.0.1'));
    expect(!requests.length, `models: requests left the page: ${requests.join(' | ')}`);
    expect(!pageErrors(page).length, `models: page errors ${pageErrors(page).join(' | ')}`);
    await page.close();
}
{
    // A reload opens the screen again, model and all.
    const page = await studio();
    await wait(1500);
    const shown = await page.evaluate(screenText);
    expect(/modelview1/.test(shown), `models: after a reload the model is not shown again:\n${shown}`);
    expect(await told(page, /cube\.obj: 8 vertices/, shown), `models: after a reload the file was not read again; said: ${await page.evaluate(said)}`);
    await page.screenshot(join(out, 'model-reloaded.png'));
    expect(!pageErrors(page).length, `reload: page errors ${pageErrors(page).join(' | ')}`);
    await page.close();
}
{
    // The same on a machine that takes a second and a half to draw Argand Stage's first frame: the page waits for it.
    const late = `(() => { const next = window.requestAnimationFrame.bind(window); let ran = null;
        window.requestAnimationFrame = f => { const now = performance.now();
            if (ran === null && document.querySelector('.stage')?.dataset.state === 'running') ran = now;
            if (ran !== null && now - ran >= 1500) return next(f);
            setTimeout(() => window.requestAnimationFrame(f), 30); return 1; }; })()`;
    const page = await studio('', late);
    await wait(1500);
    const shown = await page.evaluate(screenText);
    expect(/modelview1/.test(shown), `models: after a reload with late first frames the model is not shown again:\n${shown}`);
    expect(!pageErrors(page).length, `late frames: page errors ${pageErrors(page).join(' | ')}`);
    console.log('models: dropped, picked, refused and reopened');
    await page.close();
}

// programs: a program in C, Rust, Go, Python or TypeScript dropped on the
// stage, or chosen with the same picker, opens as a project, read without
// running it, after the question about an open screen that is not saved; a
// refused one says why and leaves the screen as it was; the
// page connects nowhere for it and its policy is the one it had.
{
    const fixture = name => readFileSync(new URL(`../../tests/fixtures/import/${name}`, import.meta.url), 'utf8');
    const page = await studio();
    await page.evaluate(watch);
    const csp = await page.evaluate(`document.querySelector('meta[http-equiv="Content-Security-Policy"]').content`);
    const connect = /connect-src ([^;]*)/.exec(csp ?? '')?.[1];
    expect(connect === "'self' https://raw.githubusercontent.com", `programs: connect-src is ${connect}`);
    // The button hides no file: a row of the desk may ask for one of any kind, and Argand Stage says what it cannot use.
    const button = await page.evaluate(`(() => { const i = document.getElementById('model-file'); return [i.accept, i.closest('label').textContent.trim()]; })()`);
    expect(button[0] === '' && button[1] === 'open a file', `programs: the button "${button[1]}" takes only ${button[0]}`);
    await page.evaluate(drop('hello.py', fixture('hello.py')));
    await wait(1500);
    // The page opened on the model of the last visit, on a screen that is not saved: Argand Stage asks before it puts that away.
    let shown = await page.evaluate(screenText);
    expect(/Importing a program puts this screen away/.test(shown), `programs: nothing was asked before the open screen was put away:\n${shown}`);
    await page.key('keyDown', {key: 'd', code: 'KeyD', windowsVirtualKeyCode: 68, text: 'd'});
    await page.key('keyUp', {key: 'd', code: 'KeyD', windowsVirtualKeyCode: 68});
    await wait(2500);
    shown = await page.evaluate(screenText);
    expect(await told(page, /hello\.py \(Python\): 7 scene commands read; 1 piece\./, shown), 'programs: the dropped program was not read');
    expect(/tide · 12 m/.test(shown) && /Harbour/.test(shown), 'programs: the dropped program is not on the stage');
    await page.screenshot(join(out, 'program-dropped.png'));
    await page.evaluate(pick('bad.rs', 'fn main() {}\nconst S: &str = r#"{"op":"label","id":"a",}"#;\n'));
    await wait(1500);
    shown = await page.evaluate(screenText);
    expect(await told(page, /bad\.rs: line 2: a scene command that is not valid JSON/, shown), 'programs: the bad program was not refused with its line');
    expect(/Harbour/.test(shown), 'programs: a refused program changed the open screen');
    await page.screenshot(join(out, 'program-refused.png'));
    await page.evaluate(pick('hello.go', fixture('hello.go')));
    await wait(2500);
    shown = await page.evaluate(screenText);
    expect(await told(page, /hello\.go \(Go\): 5 scene commands read; 1 piece\./, shown), 'programs: the picked program was not read');
    // The import sheet lists what it read, by line.
    await page.key('keyDown', {key: 'i', code: 'KeyI', windowsVirtualKeyCode: 73, text: 'i'});
    await page.key('keyUp', {key: 'i', code: 'KeyI', windowsVirtualKeyCode: 73});
    await wait(800);
    shown = await page.evaluate(screenText);
    expect(/W H A T   I T   R E A D/.test(shown) && /line 24: the text of label `level` is computed/.test(shown), 'programs: the import sheet does not list what it read');
    await page.screenshot(join(out, 'program-sheet.png'));
    // A path typed into the sheet is one on the person's machine, which no page can see: it says what to do instead.
    for (const letter of '/home/me/a.c') {
        if (letter === '/') await press(page, '/', 'Slash', 191, '/');
        else if (letter === '.') await press(page, '.', 'Period', 190, '.');
        else await type(page, letter);
    }
    await enter(page);
    await wait(800);
    shown = (await page.evaluate(screenText)).replace(/\s+/g, ' ');
    expect(/This page cannot see files on your machine\. Drop the file/.test(shown) && !/No such file/.test(shown), `programs: a path the page cannot see is not explained:\n${shown}`);
    await escape(page);
    await wait(400);
    // A file of another kind is not swallowed: Argand Stage names it, and says where it could go.
    await page.evaluate(drop('notes.xyz', 'nothing Argand Stage knows'));
    await wait(1200);
    shown = (await page.evaluate(screenText)).replace(/\s+/g, ' ');
    expect(/notes\.xyz was not used\./.test(shown), `programs: a dropped file that nothing takes is swallowed without a word:\n${shown}`);
    // A picture becomes a Picture; a file that only calls itself one is refused with a reason.
    const dot = Buffer.from('iVBORw0KGgoAAAANSUhEUgAAAAIAAAACCAYAAABytg0kAAAAEklEQVR4nGP4z8AAQkAMJEAsAEPOB/kTdAflAAAAAElFTkSuQmCC', 'base64');
    await page.evaluate(pickBytes('dot.png', dot));
    await wait(1200);
    shown = (await page.evaluate(screenText)).replace(/\s+/g, ' ');
    expect(await told(page, /dot\.png: 2 by 2 pixels, 1 KiB, in imageview1\./, shown), `programs: a picture chosen with the button was not read:\n${shown}`);
    await page.evaluate(drop('not.gif', 'not a picture'));
    await wait(1200);
    shown = (await page.evaluate(screenText)).replace(/\s+/g, ' ');
    expect(await told(page, /not\.gif: This is not a PNG, JPEG or GIF file\./, shown), `programs: a file that is no picture is taken for one:\n${shown}`);
    // One chosen with the button goes the same way: a TheDraw font becomes a font of the screen.
    await page.evaluate(pickBytes('harbour.tdf', tdfFont('Harbour')));
    await wait(1200);
    shown = (await page.evaluate(screenText)).replace(/\s+/g, ' ');
    expect(await told(page, /tdffont1 made from 257 bytes/, shown), `programs: a font chosen with the button was not read:\n${shown}`);
    // Escape leaves the code view.
    const code = async () => /\blanguage\b/.test(await page.evaluate(screenText));      // the words at its foot
    await press(page, 'c', 'KeyC', 67, 'c');
    await wait(1200);
    expect(await code(), 'programs: c did not open the code view');
    await escape(page);
    await wait(1200);
    expect(!await code(), 'programs: Escape did not leave the code view');
    const outside = page.logs.filter(l => l.startsWith('request:') && !l.includes('127.0.0.1'));
    expect(!outside.length, `programs: requests left the page: ${outside.join(' | ')}`);
    expect(!pageErrors(page).length, `programs: page errors ${pageErrors(page).join(' | ')}`);
    console.log('programs: dropped, picked, refused, and listed in the import sheet');
    await page.close();
}

// fonts: a font of the tdfiglet collection by path, fetched by the page from
// its stand-in for GitHub (?tdfiglet=/mirror/), handed to Argand Stage and kept;
// one the collection does not have is refused; the policy names one host.
{
    const page = await studio('?tdfiglet=/mirror/');
    await page.evaluate(watch);
    const csp = await page.evaluate(`document.querySelector('meta[http-equiv="Content-Security-Policy"]').content`);
    const connect = /connect-src ([^;]*)/.exec(csp ?? '')?.[1];
    expect(connect === "'self' https://raw.githubusercontent.com", `fonts: connect-src is ${connect}`);
    await page.evaluate(`document.querySelector('.stage').stage.app.text('fonts/fraktur.tdf', true), true`);
    await wait(2000);
    let shown = await page.evaluate(screenText);
    expect(await told(page, /fonts\/fraktur\.tdf read into tdffont1, from the tdfiglet collection/, shown), 'fonts: the fetched font was not read');
    expect(requests.includes('/mirror/fonts/fraktur.tdf'), 'fonts: the page did not fetch from its stand-in');
    const kept = await page.evaluate(`new Promise(resolve => { const r = indexedDB.open('argand-files', 1);
        r.onsuccess = () => { const g = r.result.transaction('files').objectStore('files').get('/tdfiglet/fonts/fraktur.tdf');
            g.onsuccess = () => resolve(g.result ? g.result.length : 0); }; })`);
    expect(kept === mirrored['/mirror/fonts/fraktur.tdf'].length, `fonts: the page's storage holds ${kept} bytes of the font`);
    await page.screenshot(join(out, 'font-fetched.png'));
    await page.evaluate(`document.querySelector('.stage').stage.app.key(0x110000, 0, ''), true`);
    await page.evaluate(`document.querySelector('.stage').stage.app.text('fonts/no-such-font.tdf', true), true`);
    await wait(1500);
    shown = await page.evaluate(screenText);
    expect(await told(page, /Could not fetch fonts\/no-such-font\.tdf from GitHub/, shown), 'fonts: a missing font was not refused');
    const outside = page.logs.filter(l => l.startsWith('request:') && !l.includes('127.0.0.1'));
    expect(!outside.length, `fonts: requests left the page: ${outside.join(' | ')}`);
    expect(!pageErrors(page).length, `fonts: page errors ${pageErrors(page).join(' | ')}`);
    console.log('fonts: fetched from the stand-in, kept, a missing one refused');
    await page.close();
}

// clipboard: the browser's own copy, cut and paste, with Argand Stage's rows. A copy on the row of a label's text puts
// the text on the clipboard, a paste over it takes what is there, and a cut takes it out.
{
    const page = await studio();
    await page.evaluate(watch);
    await page.call('Emulation.setFocusEmulationEnabled', {enabled: true});
    await page.evaluate(`(async () => { const app = document.querySelector('.stage').stage.app;
        app.key(47, 0, '/'); app.text('Label', false); app.key(0x110001, 0, ''); return true; })()`);
    await wait(1500);
    // The place of some words on the desk, in the page's pixels.
    const place = words => `(() => { const at = document.querySelector('.stage'), f = at.stage.app.kept, box = at.querySelector('canvas').getBoundingClientRect();
        const words = [...${JSON.stringify(words)}].map(c => c.codePointAt(0));
        for (let y = 0; y < f.rows; y++) for (let x = 0; x < 40; x++)
            if (words.every((c, i) => f.cells[(y * f.columns + x + i) * 4] === c))
                return {x: box.x + (x + 1.5) * box.width / f.columns, y: box.y + (y + 0.5) * box.height / f.rows};
        return null; })()`;
    const clipboard = () => page.evaluate(`navigator.clipboard.readText()`);
    const enter = async () => { for (const type of ['keyDown', 'keyUp']) await page.key(type, {key: 'Enter', code: 'Enter', windowsVirtualKeyCode: 13}); await wait(500); };
    const row = await page.evaluate(place('A quiet line'));
    expect(row, `clipboard: the label's text is not on the desk: ${await page.evaluate(screenText)}`);
    if (row) {
        await page.mouse('mousePressed', row.x, row.y);
        await page.mouse('mouseReleased', row.x, row.y);
        await wait(300);
        const chord = async kind => { const said = await page.evaluate(`chord('${kind}')`); expect(!said, `clipboard: ${kind}: ${said}`); await wait(500); };
        await chord('copy');
        expect(await page.evaluate('copies') === 1, `clipboard: copied ${await page.evaluate('copies')} times`);
        expect(await clipboard() === 'A quiet line', `clipboard: a copy left ${JSON.stringify(await clipboard())} on it`);
        await page.evaluate(`navigator.clipboard.writeText('From outside')`);
        await chord('paste');
        await enter();
        const shown = await page.evaluate(screenText);
        expect(/From outside/.test(shown), `clipboard: a paste did not put it on the row:\n${shown}`);
        await chord('cut');
        expect(await clipboard() === 'From outside' && !/From outside/.test(await page.evaluate(screenText)), 'clipboard: a cut did not take the text out');
    }
    await page.screenshot(join(out, 'clipboard.png'));
    expect(!pageErrors(page).length, `clipboard: page errors ${pageErrors(page).join(' | ')}`);
    console.log('clipboard: copied, pasted and cut with the browser\'s own events');
    await page.close();
}

// save: the Save button opens a sheet that asks the screen's name, and Escape there keeps nothing. Saved, the screen is
// offered alone, under its name in the library, and no download starts; the row leaves by itself. Pressed again, Save
// writes at once, asks nothing, and the time by the name says so: Argand Stage answers every press.
{
    const page = await studio();
    await page.evaluate(hold);
    const top = async () => (await page.evaluate(screenText)).split('\n').slice(0, 3).join('\n');
    const time = words => /saved (\d\d:\d\d:\d\d)/.exec(words)?.[1];
    expect(/not saved yet/.test(await top()), `save: a new screen does not say that it is not saved: ${await top()}`);
    expect(await clickOn(page, 'save', 0, 2), 'save: there is no Save button');
    await wait(800);
    let shown = await page.evaluate(screenText);
    expect(/S A V E /.test(shown) && /this browser/.test(shown) && /Show it in the public Gallery\?/.test(shown), 'save: the Save button did not open the sheet');
    await page.screenshot(join(out, 'save-sheet.png'));
    await escape(page);
    await wait(800);
    expect(!/S A V E /.test(await page.evaluate(screenText)) && /not saved yet/.test(await top()) && !(await rows(page)).length, 'save: Escape in the sheet kept something, or left it open');
    await clickOn(page, 'save', 0, 2);
    await wait(800);
    await type(page, 'harbour lights');
    await wait(400);
    shown = await page.evaluate(screenText);
    expect(/name +harbour lights/.test(shown), 'save: typing did not replace the name in the sheet');
    await enter(page);
    await page.waitFor(`document.querySelector('#tray a')`, 20000).catch(() => {});
    const offered = await rows(page);
    expect(offered.length === 1 && offered[0].name === 'harbour-lights.argand.json', `save: the tray holds ${JSON.stringify(offered)}`);
    expect(!(await started(page)).length, `save: a download started: ${await started(page)}`);
    if (offered.length) expect(JSON.parse(await held(page)).name === 'harbour lights', 'save: the file offered is not the project under its new name');
    await page.screenshot(join(out, 'save.png'));
    const first = time(await top());
    expect(first && /harbour lights/.test(await top()), `save: the top bar does not say it is saved: ${await top()}`);
    await page.waitFor(`!document.querySelector('#tray > div')`, 40000).catch(() => {});
    expect(!(await rows(page)).length, 'save: the row does not leave by itself');
    // Again, and once more: no sheet, no question, a later time each time.
    for (const which of ['second', 'third']) {
        const before = time(await top());
        await wait(1200);
        expect(await clickOn(page, 'save', 0, 2), `save: no Save button for the ${which} save`);
        await wait(800);
        shown = await page.evaluate(screenText);
        expect(!/S A V E /.test(shown) && !/Gallery\?/.test(shown), `save: the ${which} save asked something`);
        expect(time(await top()) && time(await top()) !== before, `save: the ${which} save did not show: ${before}, then ${time(await top())}`);
    }
    // Renamed at the top of the window, the screen's file moves at the next save, in what this browser keeps as well:
    // the old name is gone from there, and the library lists one screen of it.
    const kept = () => page.evaluate(`new Promise(resolve => { const r = indexedDB.open('argand-files', 1);
        r.onsuccess = () => { const store = r.result.transaction('files').objectStore('files'), keys = store.getAllKeys(), index = store.get('/library/index.json');
            index.onsuccess = () => resolve(JSON.stringify({files: keys.result.filter(key => key.startsWith('/library/harbour')),
                listed: JSON.parse(new TextDecoder().decode(index.result ?? new Uint8Array())).filter(entry => /harbour/.test(entry.file)).map(entry => [entry.file, entry.name])})); }; })`).then(JSON.parse);
    expect((await kept()).files.join() === '/library/harbour-lights.argand.json', `rename: before it the browser keeps ${JSON.stringify(await kept())}`);
    expect(await clickOn(page, 'harbour lights', 0, 2), 'rename: the name is not at the top');
    await wait(500);
    await type(page, 'harbour master');
    await enter(page);
    await wait(500);
    expect(/harbour master/.test(await top()) && /changes not saved/.test(await top()), `rename: the top bar says ${await top()}`);
    await clickOn(page, 'save', 0, 2);
    await wait(1500);
    expect(JSON.stringify(await kept()) === JSON.stringify({files: ['/library/harbour-master.argand.json'], listed: [['harbour-master.argand.json', 'harbour master']]}),
           `rename: after it the browser keeps ${JSON.stringify(await kept())}`);
    await page.screenshot(join(out, 'renamed.png'));
    // And Argand Stage still answers everything else.
    await clickOn(page, 'samples', 0, 2);
    await wait(800);
    expect(/S A M P L E S/.test(await page.evaluate(screenText)), 'save: after three saves the samples did not open');
    expect(!pageErrors(page).length, `save: page errors ${pageErrors(page).join(' | ')}`);
    console.log(`save: ${offered.map(o => o.name).join()} offered, and gone by itself; three saves by the button each answered`);
    await page.close();
}
{
    // A page opened later has the screen under its new name, and no other.
    const page = await studio();
    await control(page, 'l');
    await wait(1200);
    const shown = await page.evaluate(screenText);
    expect(/L I B R A R Y/.test(shown) && /harbour master/.test(shown) && !/harbour lights/.test(shown), 'rename: after a reload the library does not list the screen under its new name alone');
    expect(!pageErrors(page).length, `rename: page errors ${pageErrors(page).join(' | ')}`);
    console.log('rename: the file moved in this browser too, and stayed moved after a reload');
    await page.close();
}

await browser.close();
server.close();
if (failures.length) {
    console.log(failures.join('\n'));
    process.exitCode = 1;
} else console.log('studio files: ok');

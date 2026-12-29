// What the pages do: start the Argand applications on their stages,
// switch code tabs, and hand a full-window application its files.
import {App, Stage, Files, keptDirectories} from './host.mjs';
import {Front} from './front.mjs';
import {Console} from './console.mjs';
import {tray} from './downloads.mjs';
import {demo} from './demo.mjs';
import {Letters, drawn} from './letters.mjs';

// Before any stage starts, so that what starting says is heard too. The
// Gallery's Logbook reads it; nothing of it is stored or sent.
const heard = new Console().listen(window);

const here = new URL('.', import.meta.url);          // .../js/
const root = new URL('..', here);                    // the site's root
const VERSIONS = /*VERSIONS*/{};                     // filled by the build: a hash of each program's content
const SIZES = /*SIZES*/{};                           // and how many bytes each is, unpacked
const wasm = name => new URL(`wasm/${name}.wasm${VERSIONS[name] ? `?v=${VERSIONS[name]}` : ''}`, root).href;

const number = (el, name, fallback) => (el.dataset[name] === undefined ? fallback : Number(el.dataset[name]));

// A stage element:
//   <div class="stage" data-app="gallery" data-args='["--exhibit","orrery"]'
//        data-keys="focus|page|none" data-wheel="focus|always|never" data-tab="off"
//        data-finger="44" data-cell="9" data-columns="170" data-rows="50" data-min-columns="132"
//        data-letters="letters" data-demo="studio"><canvas></canvas><p class="poster">…</p></div>
// data-tab="off" keeps Tab out of the application: it goes past it (host.mjs, Stage).
// data-finger is how large a hint of a key is for a finger, in pixels; "1": as large as it is drawn.
// It starts when it nears the viewport and runs while it is on screen.
// A stage that only demonstrates (Argand Stage on the front page) takes no keys
// and no wheel, and the page lays a link over it that opens the application
// in the whole window, so no click reaches the application either.
async function start(el) {
    if (el.dataset.state) return;
    el.dataset.state = 'starting';
    const canvas = el.querySelector('canvas');
    const poster = el.querySelector('.poster');
    try {
        let args = el.dataset.args ? JSON.parse(el.dataset.args) : [];
        if (el.dataset.hashExhibit !== undefined && location.hash.length > 1)
            args = [...args, '--exhibit', decodeURIComponent(location.hash.slice(1)).replace(/[^a-z0-9_]/g, ''), '--inside'];
        // Another site opens beside this one, so nothing in the application is lost.
        const open = href => {
            const url = new URL(href, root);
            if (url.origin !== location.origin) window.open(url.href, '_blank', 'noopener');
            else window.location.href = url.href;
        };
        if (el.dataset.app === 'front') {
            el.stage = await Front.start(el, {sizes: Object.fromEntries(Object.entries(SIZES).map(([name, bytes]) => [wasm(name), bytes])), front: wasm('front'), play: wasm('play'), studio: wasm('studio'), parts: new URL(`parts.json${VERSIONS.parts ? `?v=${VERSIONS.parts}` : ''}`, root).href}, {open, log: (fd, line) => console.debug(`[front] ${line}`)});
            el.dataset.state = 'running';
            return;
        }
        const files = new Files();
        // Argand Stage's library lives in this browser, and so do the models dropped on its page.
        // The Gallery's journal (Starwrite) is kept here too: nothing a person writes leaves the browser.
        const kept = keptDirectories(el.dataset.app, el.dataset);
        if (kept.length) await files.persist(...kept);
        heard.attach(files);
        let fonts = null;
        const app = await App.start(wasm(el.dataset.app), {
            args, files,
            log: (fd, line) => {
                if (fonts && line.startsWith(ASKS)) fonts(line.slice(ASKS.length).trim());
                else console.debug(`[${el.dataset.app}] ${line}`);
            },
            open,
        });
        // The control of that id is the size of the letters (letters.mjs).
        const letters = el.dataset.letters ? new Letters(document.getElementById(el.dataset.letters), document.getElementById(`${el.dataset.letters}-hint`)) : null;
        const stage = new Stage(canvas, app, {
            cell: number(el, 'cell', 9),
            columns: number(el, 'columns', 0), rows: number(el, 'rows', 0),
            minColumns: number(el, 'minColumns', 40), minRows: number(el, 'minRows', 12),
            keys: el.dataset.keys ?? 'focus', wheel: el.dataset.wheel ?? 'focus', tab: el.dataset.tab !== 'off', finger: number(el, 'finger', 44),
            grid: letters?.grid,
            onquit: el.dataset.quit ? () => { window.location.href = new URL(el.dataset.quit, root).href; } : null,
        });
        el.stage = stage;
        if (el.dataset.app === 'studio') fonts = tdfiglet(app, files);
        el.dataset.state = 'running';
        letters?.rule(stage, el);
        if (el.dataset.tray) tray(document.getElementById(el.dataset.tray), files, {back: () => canvas.focus({preventScroll: true})});
        if (el.dataset.models) models(el, app, files, document.getElementById(el.dataset.models));
        if (el.dataset.demo) demo(stage, el);
    } catch (error) {
        console.error(error);
        el.dataset.state = 'failed';
        if (poster) poster.textContent = `This stage could not start: ${error.message}`;
    }
}

function stages() {
    const observer = new IntersectionObserver(entries => {
        for (const entry of entries)
            if (entry.isIntersecting) { observer.unobserve(entry.target); start(entry.target); }
    }, {rootMargin: '400px'});
    for (const el of document.querySelectorAll('.stage[data-app]')) {
        if (el.dataset.columns && el.dataset.rows) el.style.aspectRatio = `${el.dataset.columns} / ${el.dataset.rows * 2}`;
        observer.observe(el);
    }
}

// TheDraw fonts of the tdfiglet collection, by their path in its repository:
// Argand Stage asks on its output ("argand:fetch-tdf fonts/NAME.tdf"), the
// page fetches the file from GitHub's raw file host (the only address the
// page's Content-Security-Policy lets it reach besides itself), writes it to
// /tdfiglet/PATH, keeps it in this browser and pastes that path back, which
// loads it. A failed fetch pastes the path anyway and Argand Stage says why.
// ?tdfiglet=/PATH/ reads them from this site instead (a test's mirror).
const TDFIGLET = 'https://raw.githubusercontent.com/arf-io/tdfiglet/master/';
const ASKS = 'argand:fetch-tdf ';

function tdfiglet(app, files) {
    const asked = new URLSearchParams(location.search).get('tdfiglet');
    const base = asked && asked.startsWith('/') && !asked.startsWith('//') ? asked : TDFIGLET;
    return async path => {
        if (!/^(fonts|unused-fonts)\/[A-Za-z0-9][A-Za-z0-9._!#-]{0,79}\.tdf$/.test(path) || path.includes('..')) return;
        const at = `/tdfiglet/${path}`;
        try {
            const response = await fetch(base + path.replaceAll('#', '%23'), {credentials: 'omit'});
            const data = response.ok ? new Uint8Array(await response.arrayBuffer()) : null;
            if (data && data.length <= 6 << 20) {
                files.dirs.add(at.slice(0, at.lastIndexOf('/')));
                files.set(at, data);
                files.keep?.(at, data);
            } else console.warn(`tdfiglet: ${path}: ${response.status}`);
        } catch (error) { console.warn(`tdfiglet: ${path}: ${error.message}`); }
        app.text(at, true);
    };
}

// Files of one's own: a file picked, or dropped on the stage, is written into
// the application's files and its path pasted into Argand Stage, as a terminal
// pastes the path of a file dragged onto it. A Wavefront OBJ file goes under
// /models and Argand Stage reads it into a Model; it is kept in this browser
// (IndexedDB), and after a reload the page hands the last one to Argand Stage
// again; a screen saved to the library carries its model with it. A program
// in C, Rust, Go, Python or TypeScript, or a design (.json), goes under
// /imports and Argand Stage opens it as a project, reading it without running
// it. Any other file goes under /files: a picture (PNG, JPEG or GIF) becomes a
// Picture on the screen, the row of the desk that asks for a file takes one of
// its kind, or Argand Stage says that nothing does. Nothing leaves the browser.
const LAST = 'argand-studio-last-model';
const PROGRAM = /\.(c|h|rs|go|py|ts|mts|tsx|json)$/i;
// Argand Stage says how large a file may be; more than this is not read for it to say so.
const MOST = 64 * 1024 * 1024;

function models(el, app, files, input) {
    const take = async file => {
        if (!file) return;
        const model = /\.obj$/i.test(file.name), folder = model ? '/models' : PROGRAM.test(file.name) ? '/imports' : '/files';
        const name = file.name.replace(/[^A-Za-z0-9._-]+/g, '-').slice(-80);
        const path = `${folder}/${name}`;
        const data = new Uint8Array(await file.slice(0, MOST).arrayBuffer());
        files.dirs.add(folder);
        files.set(path, data);
        if (model) {
            files.keep?.(path, data);
            try { localStorage.setItem(LAST, path); } catch { /* it is still read now */ }
        }
        app.text(path, true);
        el.querySelector('canvas')?.focus();
    };
    let last = null;
    try { last = localStorage.getItem(LAST); } catch { /* no storage: nothing to show again */ }
    // Once Argand Stage has drawn itself: a path it is given before that goes nowhere, and on a busy machine the first
    // frames come later than any fixed pause.
    if (last && files.get(last)) drawn(el.stage, 3).then(() => app.text(last, true));
    el.addEventListener('dragover', event => {
        if ([...(event.dataTransfer?.types ?? [])].includes('Files')) event.preventDefault();
    });
    el.addEventListener('drop', event => {
        if (!event.dataTransfer?.files?.length) return;
        event.preventDefault();
        take(event.dataTransfer.files[0]);
    });
    input?.addEventListener('change', () => { take(input.files?.[0]); input.value = ''; });
}

function tabs() {
    for (const list of document.querySelectorAll('[role="tablist"]')) {
        const buttons = [...list.querySelectorAll('[role="tab"]')];
        const select = button => {
            for (const b of buttons) {
                const on = b === button;
                b.setAttribute('aria-selected', on);
                b.tabIndex = on ? 0 : -1;
                document.getElementById(b.getAttribute('aria-controls')).hidden = !on;
            }
        };
        list.addEventListener('click', e => { const b = e.target.closest('[role="tab"]'); if (b) select(b); });
        list.addEventListener('keydown', e => {
            const i = buttons.indexOf(document.activeElement);
            const next = e.key === 'ArrowRight' ? i + 1 : e.key === 'ArrowLeft' ? i - 1 : -1;
            if (i < 0 || next < 0 || next >= buttons.length) return;
            e.preventDefault();
            select(buttons[next]);
            buttons[next].focus();
        });
    }
}

stages();
tabs();

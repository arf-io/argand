// The front page.
//
// The front (apps/front) is a terminal program as long as the page: one window, which stays while the page is scrolled and
// is told how far. Its ground, its headings and its text are cells. The exhibits and Argand Stage hang in the places it keeps for them, each a terminal of its own with cells of its own size, its program in a thread of its
// own. They are drawn one over another on one canvas (layers.mjs), or, where the browser has no WebGL2, on one each.
import {App, Files, KEY, Stage, button, buttons, compile, modifiers} from './host.mjs?v=6c2ba85fdd73';
import {CellCanvas} from './canvas.mjs?v=326b2266464c';
import {CellLayer, LayerCanvas, cellPixels} from './layers.mjs?v=b542f75ca904';
import {player} from './player.mjs?v=d8db689abe01';
import {DEMOS, play} from './demo.mjs?v=a84ec35148b7';

const SCREEN = 8, PLAYED = 3, GLYPHS = 4, HEAD = 5;  // apps/front/page.c, hand_over_screens: a colour, whether one is played, what all is drawn with, and the screens
const STUDIO = [170, 50];
const MOST_COLUMNS = 240, MOST_ROWS = 70, FEWEST_COLUMNS = 72;
const RESTING = 2;                                  // programs kept, at rest, after their place has gone from view
const APPEAR_MS = 700;
const STILL_MS = 2600, LEAST_MS = 5200;             // a screen of components that stood this long has arrived: it is shown again
const NARROW = 92;                                  // columns of the front below which a screen of components has its first ones only
const WAKE_MS = 3000;                               // how long one at the side runs before it rests: until it has drawn itself

let made = 0;                                      // how many exhibits this page has begun

// What a program that hangs on the front is started with: an exhibit's name, a screen of components' document, or nothing.
export const argsOf = (id, scene) => id === 'studio' ? [] : id === 'front' ? ['--tour'] : scene ? ['/scene.json'] : [id];

// One exhibit, running: its thread, its clock and the cells it last sent.
class Running {
    // scene: {text, size}, a document of its own for the player, shown again and again if what is on it only arrives.
    constructor(id, module, grid, args = [id], scene = null) {
        this.id = id; this.grid = grid; this.scene = scene; this.moved = 0; this.touched = false; this.clock = 0; this.busy = true; this.frames = 0; this.appeared = null;
        this.made = ++made; this.told = {key: 0, text: 0, pointer: 0, wheel: 0};
        const take = message => this.take(message);
        const begin = this.begin = {start: {module, args, env: {AK_COLORS: 'page:desert'}, ...(scene ? {files: {[args[0]]: scene.text}} : {})}};
        try {
            this.worker = new Worker(new URL('./player.mjs?v=d8db689abe01', import.meta.url), {type: 'module'});
            this.worker.addEventListener('message', event => take(event.data));
            // No module workers, or none allowed: the program runs in the page instead.
            this.worker.addEventListener('error', event => { event.preventDefault?.(); if (!this.frames) this.inline(take, begin); });
            // With a processor to itself it may move in every picture the display shows; in the page it keeps its own pace.
            this.worker.postMessage({start: {...begin.start, env: {...begin.start.env, AK_PACE: 'display'}}});
        } catch { this.inline(take, begin); }
    }
    inline(take, begin) {
        this.worker?.terminate();
        this.worker = null;
        this.here = player(take);
        this.here(begin);
    }
    take({ready, change, failed, ended}) {
        if (ended) { this.ended = true; return; }
        if (failed) { this.failed = failed; console.warn(`argand: ${this.id}: ${failed}`); return; }
        this.busy = false;
        if (ready) return;
        if (change) { this.frames++; this.grid.apply(change); this.changed = true; this.moved = this.clock; }
    }
    // Asked for its next picture only when it has answered for the last, so a slow one drops pictures and never falls
    // behind its clock.
    tick(ms, columns, rows, reduced, glyphs) {
        this.clock += ms;
        if (this.busy || this.failed) return;
        if (this.scene && !this.touched && !reduced && this.clock > LEAST_MS && this.clock - this.moved > STILL_MS) { this.again(); return; }
        this.busy = true;
        const message = {tick: {timeUs: this.clock * 1000, columns, rows, reduced, glyphs}};
        if (this.worker) this.worker.postMessage(message); else this.here(message);
    }
    // From the beginning, in the place of what it has shown: that stays until the first new picture is there.
    again() {
        this.busy = true;
        this.clock = this.moved = 0;
        if (this.worker) this.worker.postMessage({start: {...this.begin.start, env: {...this.begin.start.env, AK_PACE: 'display'}}}); else this.here(this.begin);
    }
    // What a visitor does to it: one of App's input methods and what that takes.
    give(...input) {
        if (this.failed || this.ended) return;
        this.told[input[0]]++;
        if (input[0] !== 'pointer' || input[1] === 1) this.touched = true;
        if (this.worker) this.worker.postMessage({input}); else this.here({input});
    }
    end() { this.worker?.terminate(); this.grid.remove(); }
}

// The cells of one exhibit on a canvas of its own, for a page without WebGL2: the same calls as CellLayer.
class CellSheet {
    constructor(host) {
        this.canvas = document.createElement('canvas');
        this.canvas.className = 'screen';
        this.canvas.setAttribute('aria-hidden', 'true');
        host.append(this.canvas);
        this.cells = new CellCanvas(this.canvas, {renderer: '2d'});
        this.columns = 0; this.rows = 0; this.width = 0;
    }
    setCell(width) { this.width = width; }
    apply({columns, rows, runs, words, texts}) {
        if (columns !== this.columns || rows !== this.rows) {
            this.columns = columns; this.rows = rows;
            this.frame = {columns, rows, cells: new Uint32Array(columns * rows * 4), clusters: new Map()};
        }
        // The canvas paints what differs between two arrays of cells, so it is given a new one.
        const cells = this.frame.cells.slice(), clusters = new Map(this.frame.clusters);
        let from = 0;
        for (let r = 0; r < runs.length; r += 3) {
            const first = runs[r] * columns + runs[r + 1], n = runs[r + 2] - runs[r + 1];
            cells.set(words.subarray(from * 4, (from + n) * 4), first * 4);
            for (let i = first; i < first + n; i++) if (texts.has(i)) clusters.set(i, texts.get(i)); else clusters.delete(i);
            from += n;
        }
        this.frame = {columns, rows, cells, clusters};
        this.cells.setCellWidth(this.width / (window.devicePixelRatio || 1));
        this.cells.draw(this.frame);
    }
    place({x, y, seen, shown}) {
        const dpr = window.devicePixelRatio || 1, s = this.canvas.style;
        s.transform = `translate(${x / dpr}px, ${y / dpr}px)`;
        s.opacity = String(seen * shown);
    }
    remove() { this.canvas.remove(); }
}

export class Front extends Stage {
    // Starts the front on el, a .stage with a canvas. urls: {front, play}, the two programs.
    static async start(el, urls, {open, log}) {
        const canvas = el.querySelector('canvas');
        // ?renderer=2d asks for the page as a browser without WebGL2 shows it.
        const flat = new URLSearchParams(location.search).get('renderer') === '2d';
        const layers = flat ? null : LayerCanvas.create(canvas);
        // The code it shows is the page's own text (site/pages.mjs), which is there without the program too.
        const files = new Files();
        files.dirs.add('/code');
        for (const panel of document.querySelectorAll('[id^="feed-"][role="tabpanel"] code'))
            files.set(`/code/${panel.closest('[role="tabpanel"]').id.slice(5)}`, new TextEncoder().encode(panel.textContent));
        const app = await App.start(urls.front, {open, log, files});
        return new Front(el, canvas, app, layers, urls);
    }

    constructor(el, canvas, app, layers, urls) {
        super(canvas, app, {keys: 'focus', wheel: 'never', tap: true, cells: layers});
        this.el = el; this.layers = layers; this.urls = urls; this.slots = new Map(); this.resting = []; this.at = null;
        if (layers) {
            this.text = new CellLayer(layers);
            layers.onrestored = () => { this.dirty = true; };
        }
        // The page is as much longer than its window as the program asks for, and the program's window stays in it.
        this.page = el.parentElement;
        this.page.style.height = `calc(${1 + app.scrollLength} * 100svh)`;
        document.documentElement.classList.add('told');
        // Where the pointer left is where it was last: under no exhibit, so they turn again by themselves.
        canvas.addEventListener('pointerleave', e => {
            const p = this.cellAt(e), {columns, rows} = this.grid();
            if (e.pointerType !== 'touch') app.pointer(0, Math.max(0, Math.min(columns - 1, p.x)), Math.max(0, Math.min(rows - 1, p.y)));
        });
        // The canvas's own size in device pixels, which no arithmetic on the page's pixels gives exactly at every zoom.
        this.box = null;
        const sized = new ResizeObserver(entries => {
            const {devicePixelContentBoxSize: device} = entries[entries.length - 1];
            this.box = device ? {width: device[0].inlineSize, height: device[0].blockSize} : null;
        });
        try { sized.observe(el, {box: 'device-pixel-content-box'}); } catch { sized.observe(el); }
    }
    // Where the page is, in windows of it.
    where() {
        const box = this.page.getBoundingClientRect(), height = this.el.clientHeight || 1;
        return Math.max(0, -box.top / height);
    }
    go(windows) {
        const top = this.page.getBoundingClientRect().top + window.scrollY + windows * this.el.clientHeight;
        window.scrollTo({top, behavior: this.reduced.matches ? 'auto' : 'smooth'});
    }
    get painter() { return this.layers ? 'LayerCanvas' : this.cells.constructor.name; }

    // The front's own grid: cells a little smaller than a page's text, in whole device pixels, and what is left of the
    // width shared out between the two sides.
    grid() {
        const pixel = window.devicePixelRatio || 1, box = this.el.getBoundingClientRect();
        const width = this.box?.width ?? Math.round(box.width * pixel), height = this.box?.height ?? Math.round(box.height * pixel);
        const css = box.width < 600 ? 7 : box.width < 900 ? 7 : 7.2, cell = cellPixels(css, pixel);
        const columns = Math.max(8, Math.floor(width / cell)), rows = Math.max(4, Math.min(160, Math.floor(height / (cell * 2))));
        return {pixel, width, height, unit: cell, cell: cell / pixel, columns, rows, x: this.layers ? Math.floor((width - columns * cell) / 2) : 0, y: 0};
    }
    cellAt(e) {
        if (!this.layers) return super.cellAt(e);
        const {pixel, unit, x, y} = this.grid(), box = this.canvas.getBoundingClientRect();
        return {x: Math.floor(((e.clientX - box.left) * pixel - x) / unit), y: Math.floor(((e.clientY - box.top) * pixel - y) / (unit * 2))};
    }

    // ---- playing the one in the middle where it hangs ----
    //
    // The front says whether it is being played (a press on it or Enter begins that; Escape or a press beside it ends it).
    // The pointer is its own whenever it is over it; the keys, the wheel and a finger's strokes while it is played.
    get played() { return !!this.places?.[PLAYED]; }
    // Where an event is on the exhibit in the middle, in its cells; null beside it, or the nearest one for a held press.
    onMiddle(e, nearest = false) {
        const m = this.middle;
        if (!m?.running.frames || m.running.id === 'studio' || m.running.id === 'build-argand-now') return null;     // those only show themselves, and a press opens a page
        const {pixel} = this.grid(), box = this.canvas.getBoundingClientRect(), {width, columns, rows} = m.running.grid;
        const x = Math.floor(((e.clientX - box.left) * pixel - m.x) / width), y = Math.floor(((e.clientY - box.top) * pixel - m.y) / (width * 2));
        if (!nearest && (x < 0 || y < 0 || x >= columns || y >= rows)) return null;
        return {running: m.running, x: Math.max(0, Math.min(columns - 1, x)), y: Math.max(0, Math.min(rows - 1, y))};
    }
    give(what, ...args) {
        if (this.played && what === 'key' && args[0] === KEY.Escape) this.leave();
        else if (this.played && this.middle) this.middle.running.give(what, ...args);
        else super.give(what, ...args);
    }
    // The front hears of it and draws it in its next picture; what comes before that is already not the exhibit's.
    leave() {
        this.app.key(KEY.Escape);
        this.places[PLAYED] = 0;
        this.app.seen = null;                       // what the program says next counts, also when it says the same as before
    }
    listen() {
        const c = this.canvas;
        let held = null, over = null, finger = null;
        const leave = () => { if (over) over.give('pointer', 3, 0, 0); over = held = null; };
        c.addEventListener('pointermove', e => {
            if (e.pointerType === 'touch' && !held) return;
            const at = this.onMiddle(e, !!held);
            if (!at || (held && at.running !== held)) { leave(); return; }
            over = at.running;
            at.running.give('pointer', 0, at.x, at.y, 0, buttons(e.buttons), modifiers(e));
        });
        c.addEventListener('pointerdown', e => {
            const at = this.onMiddle(e);
            finger = null;
            if (!at) return;
            // The first touch of a finger may be a scroll: it presses when it is lifted where it came down.
            if (e.pointerType === 'touch' && !this.played) { finger = {id: e.pointerId, x: e.clientX, y: e.clientY}; return; }
            over = held = at.running;
            c.setPointerCapture?.(e.pointerId);
            at.running.give('pointer', 0, at.x, at.y, 0, 0, modifiers(e));
            at.running.give('pointer', 1, at.x, at.y, button(e.button), buttons(e.buttons), modifiers(e));
        });
        c.addEventListener('pointerup', e => {
            const at = this.onMiddle(e, !!held);
            if (held && at?.running === held) at.running.give('pointer', 2, at.x, at.y, button(e.button), buttons(e.buttons), modifiers(e));
            else if (at && finger?.id === e.pointerId && Math.hypot(e.clientX - finger.x, e.clientY - finger.y) < 12) {
                c.focus({preventScroll: true});
                for (const kind of [0, 1, 2]) at.running.give('pointer', kind, at.x, at.y, kind ? 1 : 0, kind === 1 ? 1 : 0);
            }
            held = finger = null;
        });
        for (const gone of ['pointercancel', 'pointerleave']) c.addEventListener(gone, () => { finger = null; leave(); });
        c.addEventListener('wheel', e => {
            const at = this.played ? this.onMiddle(e) : null;
            if (!at) return;
            e.preventDefault();
            this.wheelRest += e.deltaMode === 1 ? e.deltaY * 30 : e.deltaY;
            const steps = Math.trunc(this.wheelRest / 30);
            this.wheelRest -= steps * 30;
            if (steps) at.running.give('wheel', at.x, at.y, 0, Math.max(-6, Math.min(6, steps)), modifiers(e));
        }, {passive: false});
        // Without the keys it is not played.
        c.addEventListener('blur', () => { if (this.played) this.leave(); });
        super.listen();
    }

    // How a place of w by h cells of the front is filled with cells of an exhibit's own size.
    screenGrid(w, h, {pixel, unit}, id, scene) {
        const width = w * unit, height = h * unit * 2;
        // A screen of components has at least the size it was put together in, in cells as large as that leaves room for, and
        // grows into the rest.
        if (scene) {
            const cell = Math.max(2, Math.floor(Math.min(width / scene.size[0], height / scene.size[1] / 2)));
            return {cell, columns: Math.max(scene.size[0], Math.floor(width / cell)), rows: Math.max(scene.size[1], Math.floor(height / cell / 2))};
        }
        // Argand Stage demonstrates itself at the size its demonstration was made for.
        if (id === 'studio') return {cell: Math.max(2, 2 * Math.floor(Math.min(width / STUDIO[0], height / STUDIO[1] / 2) / 2)), columns: STUDIO[0], rows: STUDIO[1]};
        let cell = cellPixels(pixel < 1.75 ? 6 : 5, pixel);
        while (cell > 4 && width / cell < FEWEST_COLUMNS) cell -= 2;
        while (Math.floor(width / cell) > MOST_COLUMNS || Math.floor(height / cell / 2) > MOST_ROWS) cell += 2;
        return {cell, columns: Math.floor(width / cell), rows: Math.floor(height / cell / 2)};
    }

    picture(timeUs) {
        const at = this.grid(), before = performance.now();
        const ms = this.at === null ? 0 : Math.max(0, timeUs / 1000 - this.at);
        this.at = timeUs / 1000;
        if (this.layers) {
            const size = `${at.width} ${at.height} ${at.unit}`;
            if (size !== this.was) {
                this.was = size;
                this.dirty = true;
                this.layers.resize(at.width, at.height);
                this.text.setCell(at.unit);
            }
            this.app.scrolled(this.where());
            const change = this.app.change(timeUs, at.columns, at.rows);
            if (change) { this.text.apply(change); this.dirty = true; }
        } else {
            this.app.scrolled(this.where());
            this.cells.setCellWidth(at.cell);
            this.cells.draw(this.app.frame(timeUs, at.columns, at.rows));
        }
        const wanted = this.app.scrollWanted();
        if (wanted !== null) this.go(wanted);
        const numbers = this.app.screens();
        if (numbers) {
            this.places = numbers;
            this.dirty = true;
            // While it is played a finger's strokes are its own, and not the page's to scroll by.
            const strokes = this.played ? 'none' : '';
            if (this.canvas.style.touchAction !== strokes) this.canvas.style.touchAction = strokes;
        }
        const between = performance.now();
        const screens = this.placed ? this.hang(at, ms) : [];
        this.placed = true;                         // the exhibits are asked for once the front itself stands
        if (this.layers) {
            if (this.dirty) {
                this.layers.draw([{grid: this.text, x: at.x, y: at.y}, ...screens]);
                this.pictures = (this.pictures ?? 0) + 1;
            }
        } else for (const s of screens) s.grid.place(s);
        this.dirty = false;
        this.spent(between - before, performance.now() - between);
        this.options.onframe?.(null);
    }

    // The document of a screen of components: null until it has come, undefined for what is none.
    sceneOf(id, columns) {
        if (!id.startsWith('parts/')) return undefined;
        if (!this.parts) {
            this.parts = new Map();
            fetch(this.urls.parts).then(r => r.json()).then(all => { for (const [name, scene] of Object.entries(all)) this.parts.set(name, {text: JSON.stringify(scene), size: scene.size}); },
                                                            error => console.warn('argand:', error));
        }
        const name = id.slice(6);
        return this.parts.get(columns < NARROW ? `${name}-narrow` : name) ?? null;
    }
    // The program a name is in, asked for the first time it is wanted: null until it has come. The front hangs in a window
    // of itself too, as the same program, which goes from part to part by itself there (--tour).
    moduleOf(id) {
        this.modules ??= new Map();
        const url = id === 'studio' ? this.urls.studio : id === 'front' ? this.urls.front : this.urls.play;
        if (!this.modules.has(url)) {
            this.modules.set(url, null);
            compile(url).then(module => this.modules.set(url, module), error => console.warn('argand:', error));
        }
        return this.modules.get(url);
    }
    // Argand Stage works by itself for as long as it hangs here.
    async demonstrate(running) {
        const app = {pointer: (...a) => running.give('pointer', ...a), key: (...a) => running.give('key', ...a), text: (...a) => running.give('text', ...a)};
        const stage = {app, get visible() { return running.asked; }};
        while (!running.frames && !running.failed) await new Promise(resolve => setTimeout(resolve, 100));
        if (!running.failed) await play(stage, document.createElement('div'), DEMOS.studio, this.reduced.matches);
    }

    // The exhibits in view: started, moved, and asked for their next picture. Returns where each is.
    hang(at, ms) {
        const n = this.places, screens = [];
        if (!n) return screens;
        const listed = new Set(), reduced = this.reduced.matches;
        this.middle = null;
        for (let i = HEAD; i + SCREEN <= n.length; i += SCREEN) {
            const [slot, piece, x, y, w, h, seen, here] = n.subarray(i, i + SCREEN), id = this.app.name(piece);
            listed.add(slot);
            const scene = this.sceneOf(id, at.columns);
            if (scene === null) continue;
            const fit = this.screenGrid(w, h, at, id, scene);
            let running = this.slots.get(slot);
            if (running && running.scene !== (scene ?? null)) { running.end(); this.slots.delete(slot); running = undefined; this.layers?.tidy(); }
            // One that was left with its own key starts again.
            if (running?.ended) { running.end(); this.slots.delete(slot); running = undefined; this.layers?.tidy(); }
            if (!running) {
                // The middle one first: the others wait until it has shown something.
                if (!here && ![...this.slots.values()].some(r => r.frames)) continue;
                const module = this.moduleOf(id);
                if (!module) continue;
                const rest = this.resting.findIndex(r => r.id === id && r.scene === (scene ?? null));
                running = rest >= 0 ? this.resting.splice(rest, 1)[0] : new Running(id, module, this.layers ? new CellLayer(this.layers) : new CellSheet(this.el), argsOf(id, scene), scene ?? null);
                if (id === 'studio') this.demonstrate(running);
                this.slots.set(slot, running);
            }
            const {grid} = running, left = at.x + x * at.unit;
            const inView = left < at.width && left + w * at.unit > 0;
            const near = here ? 1 : seen;
            grid.setCell(fit.cell);
            // The one that is here runs, and one on its way out. What is next has drawn itself and rests, so that a visitor's
            // machine runs one exhibit and not three.
            running.asked = near > 0.02;
            if (running.asked || (inView && running.clock < WAKE_MS) || !running.frames || grid.columns !== fit.columns || grid.rows !== fit.rows)
                running.tick(ms, fit.columns, fit.rows, reduced, n[GLYPHS]);
            if (running.changed) { running.changed = false; this.dirty = true; }
            if (!running.frames) continue;
            running.appeared ??= this.at;
            const appeared = reduced ? 1 : Math.min(1, (this.at - running.appeared) / APPEAR_MS);
            if (appeared < 1) this.dirty = true;
            if (here) this.middle = {running, x: Math.round(left + (w * at.unit - grid.columns * grid.width) / 2), y: Math.round(at.y + y * at.unit * 2 + (h * at.unit * 2 - grid.rows * grid.width * 2) / 2)};
            screens.push({grid, ground: n.subarray(0, 3), seen, shown: appeared * appeared * (3 - 2 * appeared),
                          x: Math.round(left + (w * at.unit - grid.columns * grid.width) / 2), y: Math.round(at.y + y * at.unit * 2 + (h * at.unit * 2 - grid.rows * grid.width * 2) / 2)});
        }
        for (const [slot, running] of this.slots) if (!listed.has(slot)) {
            this.slots.delete(slot);
            this.resting.push(running);
            if (this.resting.length > RESTING) this.resting.shift().end();
            this.layers?.tidy();
        }
        return screens;
    }

    // What is shown, for a test: the grids and their cells.
    describe() {
        const {unit, columns, rows} = this.grid();
        return [{name: 'front', cell: unit, columns, rows}, ...[...this.slots].map(([slot, r]) =>
            ({name: r.id, slot, cell: r.grid.width, columns: r.grid.columns, rows: r.grid.rows, frames: r.frames, beside: !!r.worker, failed: r.failed}))];
    }
}

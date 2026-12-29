// An Argand application in a page.
//
// The applications under apps/ are C programs on the app kit. Built for
// wasm32-wasi they are the same programs with kit/kit_web.c as their run
// loop: main() builds its tree, calls argand_kit_app_run, and argand_kit_app_run parks.
// This file is the other half: a small WASI host (clock, arguments, an
// in-memory file system so fopen works), the frame loop, and the browser's
// input turned into the SDK's events. One module instance per application.
import {compile} from './programs.mjs';
import {CellCanvas} from './canvas.mjs';
import {Clipboard, browserChord} from './clipboard.mjs';
import {KeysHeld} from './keys.mjs';
import {Links, openable} from './links.mjs';
import {Files} from './files.mjs';
import {painterImports} from './painter.mjs';
import {Pointers} from './pointers.mjs';

export {Files};

const PARK = Symbol('park');
const E = {SUCCESS: 0, BADF: 8, EXIST: 20, INVAL: 28, ISDIR: 31, NOENT: 44, NOSYS: 52, NOTDIR: 54, SPIPE: 70};

export const KEY = {
    Escape: 0x110000, Enter: 0x110001, Tab: 0x110002, Backspace: 0x110003, Insert: 0x110004, Delete: 0x110005,
    Home: 0x110006, End: 0x110007, PageUp: 0x110008, PageDown: 0x110009, ArrowUp: 0x11000a, ArrowDown: 0x11000b,
    ArrowLeft: 0x11000c, ArrowRight: 0x11000d, F1: 0x11000e, F2: 0x11000f, F3: 0x110010, F4: 0x110011,
    F5: 0x110012, F6: 0x110013, F7: 0x110014, F8: 0x110015, F9: 0x110016, F10: 0x110017, F11: 0x110018, F12: 0x110019,
};
const MOD = {SHIFT: 1, ALT: 2, CONTROL: 4, SUPER: 8};

// The directories of its files that a program keeps in this browser, by its name and its stage's data attributes:
// Argand Stage's library (and the models dropped on its page), and the Gallery's journal.
export function keptDirectories(app, data = {}) {
    if (app === 'studio') return ['/library', '/tdfiglet', ...(data.models ? ['/models'] : [])];
    if (app === 'gallery') return ['/journal', '/gallery'];
    return [];
}

function wasi(state) {
    const view = () => new DataView(state.memory.buffer);
    const bytes = (at, n) => new Uint8Array(state.memory.buffer, at, n);
    const decoder = new TextDecoder(), encoder = new TextEncoder();
    const lines = {1: '', 2: ''}, read = {1: new TextDecoder(), 2: new TextDecoder()};   // a character may come in two pieces
    const fds = new Map();          // fd -> {path, at, data, length, writing, dir}
    let next = 4;
    const strings = list => {
        const encoded = list.map(s => encoder.encode(s + '\0'));
        return {encoded, size: encoded.reduce((n, e) => n + e.length, 0)};
    };
    const put = (list, pointers, buffer) => {
        const v = view();
        for (const e of list.encoded) { v.setUint32(pointers, buffer, true); bytes(buffer, e.length).set(e); pointers += 4; buffer += e.length; }
        return E.SUCCESS;
    };
    const sizes = (list, count, size) => { const v = view(); v.setUint32(count, list.encoded.length, true); v.setUint32(size, list.size, true); return E.SUCCESS; };
    const args = strings(state.args), env = strings(state.env);
    const stat = (out, type, size) => {
        const v = view();
        for (let i = 0; i < 64; i += 4) v.setUint32(out + i, 0, true);
        v.setUint8(out + 16, type);
        v.setUint32(out + 24, 1, true);
        v.setUint32(out + 32, size, true);
        return E.SUCCESS;
    };
    const resolve = (dirfd, at, n) => {
        const name = decoder.decode(bytes(at, n));
        const base = dirfd === 3 ? '/' : fds.get(dirfd)?.path;
        return base === undefined ? null : Files.norm(base + '/' + name);
    };
    const known = {
        args_sizes_get: (count, size) => sizes(args, count, size),
        args_get: (pointers, buffer) => put(args, pointers, buffer),
        environ_sizes_get: (count, size) => sizes(env, count, size),
        environ_get: (pointers, buffer) => put(env, pointers, buffer),
        clock_res_get(id, out) { view().setBigUint64(out, 1000n, true); return E.SUCCESS; },
        // The module has no zone database, so its local time is UTC: the
        // wall clock it is given is already the visitor's local time, and
        // ARGAND_KIT_ZONE (below) names the zone.
        clock_time_get(id, precision, out) {
            const ms = id === 0 ? Date.now() - new Date().getTimezoneOffset() * 60000 : performance.now();
            view().setBigUint64(out, BigInt(Math.round(ms * 1e6)), true);
            return E.SUCCESS;
        },
        random_get(at, n) { crypto.getRandomValues(bytes(at, n)); return E.SUCCESS; },
        fd_prestat_get(fd, out) {
            if (fd !== 3) return E.BADF;
            const v = view();
            v.setUint32(out, 0, true);
            v.setUint32(out + 4, 1, true);
            return E.SUCCESS;
        },
        fd_prestat_dir_name(fd, at, n) {
            if (fd !== 3) return E.BADF;
            bytes(at, 1)[0] = 0x2f;
            return E.SUCCESS;
        },
        fd_fdstat_get(fd, out) {
            const v = view(), file = fds.get(fd);
            if (fd > 3 && !file) return E.BADF;
            for (let i = 0; i < 24; i += 4) v.setUint32(out + i, 0, true);
            v.setUint8(out, fd < 3 ? 2 : fd === 3 || file.dir ? 3 : 4);
            v.setBigUint64(out + 8, 0xffffffffffffffffn, true);
            v.setBigUint64(out + 16, 0xffffffffffffffffn, true);
            return E.SUCCESS;
        },
        fd_fdstat_set_flags: () => E.SUCCESS,
        fd_filestat_get(fd, out) {
            const file = fds.get(fd);
            if (fd <= 3) return stat(out, fd === 3 ? 3 : 2, 0);
            return file ? stat(out, file.dir ? 3 : 4, file.length) : E.BADF;
        },
        path_filestat_get(dirfd, flags, at, n, out) {
            const path = resolve(dirfd, at, n);
            if (path === null) return E.BADF;
            if (state.files.dirs.has(path)) return stat(out, 3, 0);
            const data = state.files.files.get(path);
            return data ? stat(out, 4, data.length) : E.NOENT;
        },
        path_create_directory(dirfd, at, n) {
            const path = resolve(dirfd, at, n);
            if (path === null) return E.BADF;
            if (state.files.dirs.has(path) || state.files.files.has(path)) return E.EXIST;
            state.files.dirs.add(path);
            return E.SUCCESS;
        },
        path_open(dirfd, dirflags, at, n, oflags, rightsBase, rightsInheriting, fdflags, out) {
            const path = resolve(dirfd, at, n);
            if (path === null) return E.BADF;
            const CREAT = 1, DIRECTORY = 2, EXCL = 4, TRUNC = 8, APPEND = 1;
            let entry;
            if (state.files.dirs.has(path)) entry = {path, dir: true, at: 0, length: 0};
            else {
                if (oflags & DIRECTORY) return E.NOTDIR;
                const existing = state.files.files.get(path);
                if (!existing && !(oflags & CREAT)) return E.NOENT;
                if (existing && (oflags & CREAT) && (oflags & EXCL)) return E.EXIST;
                const writing = !!(oflags & (CREAT | TRUNC)) || !!(fdflags & APPEND);
                const data = existing && !(oflags & TRUNC) ? existing.slice() : new Uint8Array(0);
                entry = {path, data, length: data.length, at: fdflags & APPEND ? data.length : 0, writing};
            }
            fds.set(next, entry);
            view().setUint32(out, next++, true);
            return E.SUCCESS;
        },
        path_rename(fromfd, at, n, tofd, to, length) {
            const from = resolve(fromfd, at, n), target = resolve(tofd, to, length);
            if (from === null || target === null) return E.BADF;
            // Files only: no application here renames a directory.
            if (state.files.dirs.has(from) || state.files.dirs.has(target)) return E.ISDIR;
            return state.files.move(from, target) ? E.SUCCESS : E.NOENT;
        },
        path_unlink_file(dirfd, at, n) {
            const path = resolve(dirfd, at, n);
            if (path === null) return E.BADF;
            if (state.files.dirs.has(path)) return E.ISDIR;
            return state.files.remove(path) ? E.SUCCESS : E.NOENT;
        },
        fd_close(fd) {
            const file = fds.get(fd);
            if (!file) return fd <= 3 ? E.SUCCESS : E.BADF;
            fds.delete(fd);
            if (file.writing) {
                const data = file.data.slice(0, file.length);
                state.files.files.set(file.path, data);
                state.files.keep?.(file.path, data);
                state.files.onwrite?.(file.path, data);
            }
            return E.SUCCESS;
        },
        fd_seek(fd, offset, whence, out) {
            const file = fds.get(fd);
            if (!file || file.dir) return fd < 3 ? E.SPIPE : E.BADF;
            const base = whence === 0 ? 0 : whence === 1 ? file.at : file.length;
            const to = base + Number(offset);
            if (to < 0) return E.INVAL;
            file.at = to;
            view().setBigUint64(out, BigInt(to), true);
            return E.SUCCESS;
        },
        fd_tell(fd, out) {
            const file = fds.get(fd);
            if (!file) return E.BADF;
            view().setBigUint64(out, BigInt(file.at), true);
            return E.SUCCESS;
        },
        fd_read(fd, iovs, count, read) {
            const file = fds.get(fd);
            if (!file || file.dir) return E.BADF;
            const v = view();
            let total = 0;
            for (let i = 0; i < count; i++) {
                const at = v.getUint32(iovs + i * 8, true), n = v.getUint32(iovs + i * 8 + 4, true);
                const take = Math.max(0, Math.min(n, file.length - file.at));
                bytes(at, take).set(file.data.subarray(file.at, file.at + take));
                file.at += take;
                total += take;
                if (take < n) break;
            }
            v.setUint32(read, total, true);
            return E.SUCCESS;
        },
        fd_write(fd, iovs, count, written) {
            const v = view(), file = fds.get(fd);
            if (fd !== 1 && fd !== 2 && (!file || file.dir)) return E.BADF;
            let total = 0;
            for (let i = 0; i < count; i++) {
                const at = v.getUint32(iovs + i * 8, true), n = v.getUint32(iovs + i * 8 + 4, true);
                if (file) {
                    const end = file.at + n;
                    if (end > file.data.length) {
                        const grown = new Uint8Array(Math.max(end, file.data.length * 2, 1024));
                        grown.set(file.data.subarray(0, file.length));
                        file.data = grown;
                    }
                    file.data.set(bytes(at, n), file.at);
                    file.at = end;
                    file.length = Math.max(file.length, end);
                    file.writing = true;
                } else lines[fd] += read[fd].decode(bytes(at, n).slice(), {stream: true});
                total += n;
            }
            v.setUint32(written, total, true);
            for (const k of [1, 2]) {
                let nl;
                while ((nl = lines[k].indexOf('\n')) >= 0) { state.log(k, lines[k].slice(0, nl)); lines[k] = lines[k].slice(nl + 1); }
            }
            return E.SUCCESS;
        },
        fd_sync: () => E.SUCCESS,
        fd_datasync: () => E.SUCCESS,
        sched_yield: () => E.SUCCESS,
        proc_exit(code) { throw new Error(`the application exited with status ${code}`); },
    };
    return new Proxy(known, {get: (target, name) => target[name] ?? (() => E.NOSYS)});
}

export {compile};

// One running application.
export class App {
    // options: args (after the program name), files (a Files), log(fd, line),
    // open(url) for argand_kit_app_open, copy(text) for what the application copies: the oncopy that its stage sets, which
    // is the browser's clipboard, else false;
    // env: more of the program's environment. url may be a compiled module.
    static async start(url, {args = [], env = {}, files = new Files(), log = () => {}, open = () => {},
                             copy = null} = {}) {
        const module = url instanceof WebAssembly.Module ? url : await compile(url);
        const zone = new Intl.DateTimeFormat('en', {timeZoneName: 'short'}).formatToParts(new Date()).find(p => p.type === 'timeZoneName')?.value ?? '';
        const said = Object.entries(env).map(([name, value]) => `${name}=${value}`);
        if (/^[A-Za-z0-9+: -]{1,15}$/.test(zone)) said.push(`ARGAND_KIT_ZONE=${zone}`);
        const state = {memory: null, args: ['argand', ...args], env: said, files, log};
        const decoder = new TextDecoder();
        const instance = await WebAssembly.instantiate(module, {
            wasi_snapshot_preview1: wasi(state),
            argand: {
                ...painterImports(state),
                park() { throw PARK; },
                open(at, n) { open(decoder.decode(new Uint8Array(state.memory.buffer, at, n).slice())); },
                copy(at, n) { return (copy ?? state.oncopy)?.(decoder.decode(new Uint8Array(state.memory.buffer, at, n).slice())) ? 1 : 0; },
            },
        });
        state.memory = instance.exports.memory;
        try {
            instance.exports._start();
        } catch (error) {
            if (error !== PARK) throw error;
        }
        if (!instance.exports.argand_kit_web_running()) throw new Error('the application did not start');
        return new App(instance.exports, files, state);
    }

    constructor(exports, files, state = {}) {
        this.x = exports; this.files = files; this.state = state; this.encoder = new TextEncoder(); this.decoder = new TextDecoder();
        this.columns = 0; this.rows = 0;
    }
    get running() { return !!this.x.argand_kit_web_running(); }
    set reduced(value) { this.x.argand_kit_web_reduced(value ? 1 : 0); }

    withText(text, call) {
        if (!text) return call(0, 0);
        const data = this.encoder.encode(text);
        const at = this.x.argand_kit_web_alloc(data.length);
        new Uint8Array(this.x.memory.buffer, at, data.length).set(data);
        try { return call(at, data.length); } finally { this.x.argand_kit_web_free(at); }
    }

    // Advance to timeUs and return the frame: {columns, rows, cells, clusters}.
    frame(timeUs, columns, rows) {
        const result = this.x.argand_kit_web_frame(timeUs, columns, rows);
        columns = Math.max(8, columns); rows = Math.max(4, rows);
        // -1: nothing was asked to be drawn again, so the last frame stands (the presenter sees the same cells).
        if (result === -1 && this.shown && this.shown.columns === columns && this.shown.rows === rows) return this.shown;
        if (result) throw new Error(`argand: frame failed (${result})`);
        const cells = new Uint32Array(this.x.memory.buffer, this.x.argand_kit_web_cells(), columns * rows * 4).slice();
        const clusters = new Map();
        for (let i = 0, n = columns * rows; i < n; i++)
            if (cells[i * 4 + 3] & 4) {
                const at = this.x.argand_kit_web_glyph(i % columns, Math.floor(i / columns));
                clusters.set(i, this.decoder.decode(new Uint8Array(this.x.memory.buffer, at, this.x.argand_kit_web_length()).slice()));
            }
        this.columns = columns; this.rows = rows;
        this.shown = {columns, rows, cells, clusters};
        return this.shown;
    }
    // Advance to timeUs and return only what differs from the frame before, or null where nothing does:
    // {columns, rows, runs, words, texts}: runs of changed cells (row, first column, column after the last), the four
    // words of each of those cells one after another, and the text of each that is more than one scalar, by its index
    // in the grid. The arrays are the caller's to keep or to send to another thread.
    change(timeUs, columns, rows) {
        columns = Math.max(8, columns); rows = Math.max(4, rows);
        const result = this.x.argand_kit_web_frame(timeUs, columns, rows);
        if (result === -1) return null;
        if (result) throw new Error(`argand: frame failed (${result})`);
        const {buffer} = this.x.memory, spans = new Int32Array(buffer, this.x.argand_kit_web_changed(), rows * 2), runs = [];
        let count = 0;
        for (let y = 0; y < rows; y++) {
            const first = spans[y * 2], last = spans[y * 2 + 1];
            if (last > first) { runs.push(y, first, last); count += last - first; }
        }
        if (!count) return null;
        const cells = new Uint32Array(buffer, this.x.argand_kit_web_cells(), columns * rows * 4), words = new Uint32Array(count * 4), clusters = [];
        let to = 0;
        for (let r = 0; r < runs.length; r += 3) {
            const from = runs[r] * columns + runs[r + 1], n = runs[r + 2] - runs[r + 1];
            words.set(cells.subarray(from * 4, (from + n) * 4), to * 4);
            for (let i = 0; i < n; i++) if (words[(to + i) * 4 + 3] & 4) clusters.push(from + i);
            to += n;
        }
        const texts = new Map(clusters.map(i => {
            const at = this.x.argand_kit_web_glyph(i % columns, Math.floor(i / columns));
            return [i, this.decoder.decode(new Uint8Array(this.x.memory.buffer, at, this.x.argand_kit_web_length()).slice())];
        }));
        return {columns, rows, runs: Int32Array.from(runs), words, texts};
    }
    // The places the program keeps for others (apps/kit/kit.h, argand_kit_app_screens), where they have changed since they were last
    // asked for; null where they have not.
    screens() {
        const version = this.x.argand_kit_web_screens_version();
        if (version === (this.seen ?? 0)) return null;
        this.seen = version;
        return new Float32Array(this.x.memory.buffer, this.x.argand_kit_web_screens(), this.x.argand_kit_web_screens_count()).slice();
    }
    // A program longer than its window: how many windows more, where the page is in it, and where the program asks it to go.
    get scrollLength() { return this.x.argand_kit_web_scroll_length(); }
    scrolled(windows) { this.x.argand_kit_web_scrolled(windows); }
    scrollWanted() { const wanted = this.x.argand_kit_web_scroll_wanted(); return wanted < 0 ? null : wanted; }
    // How far the program behind one of those names is (apps/kit/kit.h, ArgandKitPart), and the name whose program somebody
    // wants tried again, or null.
    part(index, state, came, percent) { this.x.argand_kit_web_part(index, state, came ? 1 : 0, percent); }
    // When they are fetched: 1 early, 2 when their place is reached, 3 only when asked for (ArgandKitPartsWhen). is: says it.
    partsWhen(is) { if (is !== undefined) this.x.argand_kit_web_parts_when_is(is); return this.x.argand_kit_web_parts_when(); }
    partAgain() { const index = this.x.argand_kit_web_part_again(); return index < 0 ? null : index; }
    // What it is drawn with (ArgandGlyphStyle), whatever it says itself; 0 leaves it to the program.
    set glyphs(style) { this.x.argand_kit_web_glyphs(style); }
    // The name one of those numbers stands for.
    name(index) { return this.decoder.decode(new Uint8Array(this.x.memory.buffer, this.x.argand_kit_web_name(index), this.x.argand_kit_web_name_length(index)).slice()); }
    // All of them, in the order of their numbers.
    names() { const all = []; for (let i = 0; this.x.argand_kit_web_name_length(i); i++) all.push(this.name(i)); return all; }
    // state: 0 goes down, 1 repeats, 2 comes up; without one it goes down and comes up. place is where the key is (keys.mjs).
    key(key, modifiers = 0, text = '', state, place = 0) {
        if (state === 2 && !this.releases) return 0;
        const result = this.withText(text, (at, n) => this.x.argand_kit_web_key(key, modifiers, state ?? 0, at, n, place));
        return state === undefined && this.releases ? this.x.argand_kit_web_key(key, modifiers, 2, 0, 0, place) : result;
    }
    // Whether the program is told when keys come up.
    get releases() { return !!this.x.argand_kit_web_key_release(); }
    // The browser hears no more of the keys that are down.
    letGoKeys() { return this.releases ? this.x.argand_kit_web_let_go_keys() : 0; }
    // Tab, or Shift+Tab: true when it went to something in the program, false when it is the page's.
    tab(back = false) {
        const held = back ? MOD.SHIFT : 0;
        this.key(KEY.Tab, held, '', 0);
        const used = this.used;                             // before the release, which is a key of its own
        this.key(KEY.Tab, held, '', 2);
        return used;
    }
    // Whether the program had a use for what it was last given.
    get used() { return this.x.argand_kit_web_used() === 1; }
    // What Tab is on and shows, {id, data, section, x, y, columns, rows} in cells, or null.
    get stop() {
        const at = this.x.argand_kit_web_stop();
        if (!at) return null;
        const [id, data, section, x, y, columns, rows] = new Int32Array(this.x.memory.buffer, at, 7);
        return {id, data, section, x, y, columns, rows};
    }
    // The focus is elsewhere in the page: the next Tab comes to the first thing in the program, and Shift+Tab to the last.
    outside() { this.x.argand_kit_web_outside(); }
    text(text, paste = false) { return this.withText(text, (at, n) => this.x.argand_kit_web_text(at, n, paste ? 1 : 0)); }
    // Copy, cut or select all ('copy', 'cut', 'all') for what has the focus: true when it was used. oncopy gets the text.
    clipboard(kind) { return this.x.argand_kit_web_clipboard(['copy', 'cut', 'all'].indexOf(kind)) === 1; }
    set oncopy(take) { this.state.oncopy = take; }
    // The browser's own copy, cut or select all: what the program copied for it, or null. A key pressed for it that the
    // program has no such use for is the key it was, as a terminal sends it.
    ask(kind, keyed = false) {
        const {oncopy} = this.state;
        let got = null;
        this.oncopy = text => { got = text; return true; };
        try {
            if (!this.clipboard(kind) && keyed) this.key((kind === 'copy' ? 'c' : 'x').codePointAt(0), MOD.CONTROL);
        } finally { this.oncopy = oncopy; }
        return got;
    }
    // Whether a paste would go into something now.
    get takesText() { return !!this.x.argand_kit_web_takes_text(); }
    // The frame's links where they have changed since they were last asked for, else null (links.mjs).
    links() {
        const at = this.x.argand_kit_web_links();
        return at ? new Uint8Array(this.x.memory.buffer, at, this.x.argand_kit_web_length()).slice() : null;
    }
    // finger: what reach() says of the event, 0 for a mouse.
    pointer(kind, x, y, button = 0, pressed = 0, modifiers = 0, finger = 0) { return this.x.argand_kit_web_pointer(kind, x | 0, y | 0, button, pressed, modifiers, finger); }
    // Whether the program wants each finger as a pointer of its own.
    get fingers() { return !!this.x.argand_kit_web_fingers?.(); }
    // One of them, or the mouse and the pen as finger 0; what: what Pointers says of it; large: what reach() says.
    finger(kind, x, y, button, pressed, modifiers, {finger, device = 0, pressure = 0, dx = 0, dy = 0}, large = 0) {
        return this.x.argand_kit_web_finger(kind, x | 0, y | 0, button, pressed, modifiers, finger, device, pressure, dx, dy, large);
    }
    wheel(x, y, dx, dy, modifiers = 0) { return this.x.argand_kit_web_wheel(x | 0, y | 0, dx | 0, dy | 0, modifiers); }
}

export const modifiers = e => (e.shiftKey ? MOD.SHIFT : 0) | (e.altKey ? MOD.ALT : 0) | (e.ctrlKey ? MOD.CONTROL : 0) | (e.metaKey ? MOD.SUPER : 0);
export const buttons = mask => (mask & 1 ? 1 : 0) | (mask & 4 ? 2 : 0) | (mask & 2 ? 4 : 0);
// The cells that a finger takes, columns above and rows in the low 16 bits, where a cell is so many CSS pixels wide and twice
// as high: a hint of a key is at least that large for it. 0 for a mouse and a pen, which hit what they see.
export const FINGER = 44;
export const reach = (e, cell, pixels = FINGER) => {
    if (e.pointerType !== 'touch' || !(cell > 0) || !(pixels > 0)) return 0;
    const cells = size => Math.min(256, Math.ceil(pixels / size));
    return cells(cell) << 16 | cells(cell * 2);
};
export const button = index => (index === 0 ? 1 : index === 1 ? 2 : index === 2 ? 4 : 0);

// A stage: a canvas that an application fills. The grid follows the
// element's size; the application runs while the stage is on screen.
//   keys: 'focus' (the canvas takes keys while focused), 'page' (the whole
//         page's keys go to it) or 'none'
//   wheel: 'always', or 'focus' so a page still scrolls past an unfocused stage
//   tab: Tab and Shift+Tab go through what can be clicked in the application, and after the last and before the first on
//        through the page. false: the application is one step of the page, and Tab never goes into it. In either case Escape,
//        when the application has no use for it, and then Tab leaves, also where a program keeps Tab for itself
//   fps: 0 (the default) draws every frame the display shows; a number caps it
//   cells: what shows the cells, where it is not a canvas of cells
//   finger: how large a hint of a key is for a finger, in CSS pixels, however small it is drawn; 1: as it is drawn
//   grid: who says how many cells there are and how large, where that is not this (letters.mjs)
//   tap: a finger presses when it is lifted where it came down, so one that only scrolls the page presses nothing;
//        without it a program that asks for fingers (ArgandKitAppOptions.fingers) gets each of them
const ASLEEP_MS = 10000;                            // no picture takes this long: the machine was asleep
export class Stage {
    constructor(canvas, app, {cell = 9, minColumns = 40, minRows = 12, maxColumns = 400, maxRows = 160, columns = 0, rows = 0,
                              keys = 'focus', wheel = 'focus', tab = true, finger = FINGER, onquit = null, onframe = null, fps = 0, cells = null, tap = false, grid = null} = {}) {
        this.canvas = canvas; this.app = app; this.cells = cells ?? new CellCanvas(canvas, {cellWidth: cell});
        this.options = {cell, minColumns, minRows, maxColumns, maxRows, columns, rows, keys, wheel, tab, finger, onquit, onframe, fps, tap, grid};
        this.epoch = null; this.visible = true; this.paused = false; this.raf = 0; this.last = -1e9; this.wheelRest = 0; this.cost = [0, 0];
        this.gone = new AbortController();                          // what it listens to ends with it
        this.reduced = matchMedia('(prefers-reduced-motion: reduce)');
        app.reduced = this.reduced.matches;
        this.reduced.addEventListener?.('change', () => { this.app.reduced = this.reduced.matches; }, {signal: this.gone.signal});
        this.tick = this.tick.bind(this);
        this.observe();
        this.listen();
        this.schedule();
    }

    // Whole cells that fit the canvas's box: fit the width, then let the
    // cell grow so the grid is never wider than maxColumns. A stage given
    // columns and rows keeps exactly that grid and sizes the cell to it.
    grid() {
        const o = this.options;
        if (o.grid) return o.grid(this.canvas.parentElement, o);
        const box = this.canvas.parentElement.getBoundingClientRect();
        if (o.columns && o.rows) {
            const dpr = window.devicePixelRatio || 1;
            const px = Math.max(2, Math.floor(Math.min(box.width / o.columns, box.height / (o.rows * 2)) * dpr + 0.01));
            return {cell: px / dpr, columns: o.columns, rows: o.rows};
        }
        let cell = o.cell;
        if (box.width / cell > o.maxColumns) cell = box.width / o.maxColumns;
        if (box.width / cell < o.minColumns) cell = box.width / o.minColumns;
        const dpr = window.devicePixelRatio || 1;
        cell = Math.max(2, Math.round(cell * dpr)) / dpr;
        const columns = Math.max(8, Math.floor(box.width / cell + 0.001));
        const rows = Math.min(o.maxRows, Math.max(o.minRows, Math.floor(box.height / (cell * 2) + 0.001)));
        return {cell, columns, rows};
    }

    // Another application on the same canvas, from its own beginning.
    show(app) {
        this.app = app;
        this.hear();
        app.reduced = this.reduced.matches;
        this.epoch = null; this.paused = false;
        this.schedule();
    }
    // The canvas is left as it is, and nothing runs or listens any more.
    stop() {
        this.dead = true;
        this.gone.abort();
        this.seen?.disconnect();
        cancelAnimationFrame(this.raf);
        this.raf = 0;
        this.app = null;
    }

    observe() {
        this.seen = new IntersectionObserver(entries => {
            this.visible = entries[entries.length - 1].isIntersecting;
            if (!this.visible) this.paused = true;
            this.schedule();
        }, {rootMargin: '80px'});
        this.seen.observe(this.canvas);
        document.addEventListener('visibilitychange', () => { if (document.hidden) this.paused = true; this.schedule(); }, {signal: this.gone.signal});
    }
    schedule() {
        if (this.raf || !this.visible || document.hidden || this.dead) return;
        this.raf = requestAnimationFrame(this.tick);
    }
    tick(at) {
        this.raf = 0;
        if (!this.visible || document.hidden) return;          // asked for before it went out of sight
        // Every frame the display shows (60, 120, 240 a second, as it refreshes), unless fps asks for fewer.
        if (!this.options.fps || at - this.last >= 1000 / this.options.fps - 2) {
            this.last = at;
            // The application's clock only runs while it is being shown. It is the display's clock: a machine that takes
            // long over a picture shows fewer of them, and the motion keeps its pace.
            if (this.epoch === null) this.epoch = at; else if (this.paused || at - this.shown > ASLEEP_MS) this.epoch += at - this.shown - 16;
            this.paused = false;
            this.shown = at;
            try { this.picture((at - this.epoch) * 1000); } catch (error) {
                this.dead = true;
                console.error(error);
                this.canvas.dispatchEvent(new CustomEvent('argand-error', {detail: error, bubbles: true}));
                return;
            }
        }
        this.schedule();
    }

    // One picture, at this moment of the application's clock.
    picture(timeUs) {
        const {cell, columns, rows} = this.grid();
        this.cells.setCellWidth(cell);
        const before = performance.now();
        const frame = this.app.frame(timeUs, columns, rows);
        const between = performance.now();
        this.cells.draw(frame);
        this.links.take(this.app.links?.() ?? null);
        this.spent(between - before, performance.now() - between);
        this.options.onframe?.(frame);
    }
    // Milliseconds per frame, smoothed: [the application, the canvas].
    spent(application, canvas) {
        this.cost[0] += (application - this.cost[0]) * 0.1;
        this.cost[1] += (canvas - this.cost[1]) * 0.1;
    }

    cellAt(e) { return this.cells.cellAt(e.clientX, e.clientY); }
    get focused() { return document.activeElement === this.canvas || (!!this.field && document.activeElement === this.field); }
    // What it copied for the browser, or a promise of it.
    ask(kind, keyed) {
        const got = this.app.ask(kind, keyed);
        this.afterInput();
        return got;
    }
    // What it copies without being asked is put on the clipboard.
    hear() { if (this.clipboard) this.app.oncopy = text => this.clipboard.put(text); }
    // Whose the keys and the pasted text are: the application's, unless a stage has more than one (front.mjs).
    give(what, ...args) { return this.app[what](...args); }
    // Tab for the one the keys belong to: true when it used it, false when the page has it. A stage that has to ask another
    // thread first answers with a promise, and the page's part is then done by hand.
    tab(back) { return this.app.tab(back); }
    // The keys come to the canvas with Tab: to the first thing in it, or the last.
    enter(back) { this.app.outside(); this.tab(back); }
    outside() { this.app?.outside(); }
    // Tab goes on in the page from here. Where nothing follows, the next Tab is the browser's own bar.
    pass(back) {
        const list = [...document.querySelectorAll('a[href], button, input, select, textarea, summary, iframe, [tabindex], [contenteditable]')]
            .filter(el => el === this.canvas || (el.tabIndex >= 0 && !el.disabled && el.getClientRects().length && getComputedStyle(el).visibility !== 'hidden'));
        const next = list[list.indexOf(this.canvas) + (back ? -1 : 1)];
        if (next) next.focus(); else document.activeElement?.blur();
    }
    afterInput() {
        if (!this.app.running && this.options.onquit) { const quit = this.options.onquit; this.options.onquit = null; quit(); }
    }

    listen() {
        const c = this.canvas, o = this.options, {signal} = this.gone;
        this.links = new Links(c);
        if (o.keys !== 'none') {
            // Where the browser's menu and a phone's keyboard find text to edit (clipboard.mjs).
            this.field = Object.assign(document.createElement('textarea'), {tabIndex: -1, autocomplete: 'off', autocapitalize: 'off', spellcheck: false});
            this.field.setAttribute('aria-label', 'Text for the program');
            this.field.style.cssText = 'position: absolute; left: 0; top: 0; width: 1px; height: 1px; opacity: 0; padding: 0; border: 0; ' +
                                       'resize: none; overflow: hidden; pointer-events: none';
            c.after(this.field);
            signal.addEventListener('abort', () => this.field.remove());
            this.clipboard = new Clipboard(c, this.field, {
                ask: (kind, keyed) => this.ask(kind, keyed), paste: text => { this.give('text', text, true); this.afterInput(); },
                active: () => this.focused || (o.keys === 'page' && !document.activeElement?.matches('input, textarea, select, [contenteditable]')),
                cancel: () => this.app.pointer(3, 0, 0), signal,
            });
            this.hear();
        } else c.addEventListener('contextmenu', e => e.preventDefault(), {signal});
        // A finger has no hover, and the program hears of it only while it is down.
        const pointers = new Pointers(), fingers = !o.tap && this.app.fingers;
        const large = e => reach(e, this.grid().cell, o.finger);
        const tell = (kind, p, e, button = 0, held = e.buttons) => {
            const size = kind ? large(e) : 0;
            if (!fingers) return this.app.pointer(kind, p.x, p.y, button, buttons(held), modifiers(e), size);
            const r = c.getBoundingClientRect(), {columns = 1, rows = 1} = this.cells.frame ?? {};
            return this.app.finger(kind, p.x, p.y, button, buttons(held), modifiers(e), pointers.say(e, {width: r.width / columns, height: r.height / rows}), size);
        };
        c.addEventListener('pointermove', e => { const p = this.cellAt(e); this.links.hover(p); if (!fingers || e.pointerType !== 'touch' || e.buttons) tell(0, p, e); }, {signal});
        let finger = null;
        c.addEventListener('pointerdown', e => {
            if (o.tap && e.pointerType === 'touch') { finger = {id: e.pointerId, x: e.clientX, y: e.clientY}; return; }
            if (o.keys !== 'none') c.focus({preventScroll: true});       // Tab goes on from here
            const p = this.cellAt(e);
            this.links.press(p, e);
            if (!fingers || e.pointerType !== 'touch') tell(0, p, e, 0, 0);
            tell(1, p, e, button(e.button));
            this.afterInput();
            // Over text being typed the press also opens the browser's menu, and a finger the keyboard.
            if (this.clipboard && Clipboard.opens(e) && this.app?.takesText) this.clipboard.hold(e);
            else c.setPointerCapture?.(e.pointerId);
            if (e.pointerType !== 'touch') e.preventDefault();
        }, {signal});
        c.addEventListener('pointerup', e => {
            const p = this.cellAt(e);
            if (o.tap && e.pointerType === 'touch') {
                const tapped = finger?.id === e.pointerId && Math.hypot(e.clientX - finger.x, e.clientY - finger.y) < 12;
                finger = null;
                if (!tapped) return;
                this.links.press(p, e);
                this.app.pointer(0, p.x, p.y);
                this.app.pointer(1, p.x, p.y, 1, 1, 0, large(e));
            }
            tell(2, p, e, button(e.button));
            pointers.gone(e);
            this.links.release(p);
            this.afterInput();
        }, {signal});
        c.addEventListener('pointercancel', e => {
            finger = null;
            if (fingers) this.app.finger(3, 0, 0, 0, 0, 0, {finger: pointers.gone(e) ?? 0});
            else this.app.pointer(3, 0, 0);
        }, {signal});
        c.addEventListener('wheel', e => {
            if (o.wheel === 'never' || (o.wheel === 'focus' && !this.focused)) return;
            e.preventDefault();
            this.wheelRest += e.deltaMode === 1 ? e.deltaY * 30 : e.deltaY;
            const steps = Math.trunc(this.wheelRest / 30);
            if (!steps) return;
            this.wheelRest -= steps * 30;
            const p = this.cellAt(e);
            this.app.wheel(p.x, p.y, 0, Math.max(-6, Math.min(6, steps)), modifiers(e));
        }, {passive: false, signal});
        const keydown = e => {
            if (e.isComposing || browserChord(e)) return;               // copy, cut and paste come as events
            if (e.metaKey && !e.ctrlKey) {                              // the browser's own shortcuts
                if (e.key.toLowerCase() === 'a' && this.give('clipboard', 'all')) { e.preventDefault(); this.afterInput(); }
                return;
            }
            if (e.target.matches?.('select')) return;                   // a control of the page has them
            if (e.key === 'Tab') { if (this.focused && !e.ctrlKey && !e.altKey) tabbed(e); return; }
            // What else in the page has the focus gets its own keys.
            if (o.keys === 'page' && !this.focused && (e.target.matches?.('input, textarea, select, [contenteditable]') || ((e.key === 'Enter' || e.key === ' ') && e.target.matches?.('a[href], button, summary')))) return;
            let key = KEY[e.key], text = '';
            if (key === undefined) {
                const points = [...e.key];
                if (points.length !== 1) return;                        // Shift, Dead, media keys
                key = points[0].codePointAt(0);
                if (!e.ctrlKey && !e.altKey) text = e.key;
                else key = e.key.toLowerCase().codePointAt(0);
            }
            e.preventDefault();
            const place = held.down(e, key);
            this.give('key', key, modifiers(e) & ~(text ? MOD.SHIFT : 0), text, e.repeat ? 1 : 0, place);
            wayOut = key === KEY.Escape && !this.app.used;
            c.classList.add('entered');
            this.afterInput();
        };
        // The page must never hold the keyboard: a Tab nobody in the program has a use for is left to the browser.
        let wayOut = false, passing = false, came = null;
        const tabbed = e => {
            const back = e.shiftKey, used = !o.tab || wayOut ? false : this.tab(back);
            wayOut = false;
            if (used === true) { e.preventDefault(); c.classList.add('entered'); this.afterInput(); return; }
            // Back from the text field beside the canvas is to what is before the canvas.
            if (used === false) { if (back && document.activeElement !== c) { passing = true; c.focus({preventScroll: true}); passing = false; } return; }
            e.preventDefault();
            used.then(yes => { if (!yes && !this.dead && this.focused) this.pass(back); this.afterInput(); });
        };
        if (o.keys !== 'none') {
            // Whether the focus comes with Tab, and from which side.
            document.addEventListener('keydown', e => { if (e.key === 'Tab' && !this.focused) { came = {back: e.shiftKey}; setTimeout(() => { came = null; }); } }, {capture: true, signal});
            c.addEventListener('focus', () => { if (came && o.tab && !passing) { this.enter(came.back); this.afterInput(); if (this.app?.used) c.classList.add('entered'); } }, {signal});
            for (const el of [c, this.field]) el.addEventListener('blur', () => setTimeout(() => {
                if (this.dead || this.focused || !document.hasFocus()) return;          // another window: the place is kept
                c.classList.remove('entered');
                wayOut = false;
                this.outside();
            }), {signal});
        }
        const held = new KeysHeld();
        const keyup = e => {
            for (const {key, place} of held.up(e)) this.give('key', key, modifiers(e), '', 2, place);
            this.afterInput();
        };
        const blur = e => { if (!targets.includes(e.relatedTarget) && held.all().length) this.give('letGoKeys'); };
        const targets = o.keys === 'page' ? [window] : o.keys === 'focus' ? [c, this.field] : [];
        for (const target of targets) for (const [name, heard] of Object.entries({keydown, keyup, blur})) target.addEventListener(name, heard, {signal});
        // What a keyboard on the screen types has no keys.
        let composing = false;
        const typed = text => { if (text) { this.give('text', text); this.afterInput(); } };
        this.field?.addEventListener('compositionstart', () => { composing = true; }, {signal});
        this.field?.addEventListener('compositionend', e => { composing = false; this.clipboard.typed(e); typed(e.data); }, {signal});
        this.field?.addEventListener('input', e => {
            if (composing || e.isComposing) return;
            const text = this.clipboard.typed(e);
            if (e.inputType !== 'insertFromPaste') typed(text);
        }, {signal});
    }
}

// Start an application on a canvas. Returns the stage.
export async function mount(canvas, url, {args = [], files, log, open, ...stage} = {}) {
    const app = await App.start(url, {args, files, log, open: open ?? (href => { const to = openable(new URL(href, window.location.href)); if (to) window.location.href = to; })});
    return new Stage(canvas, app, stage);
}

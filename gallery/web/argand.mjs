// The Argand WASM module from JavaScript: a minimal WASI host and a
// Scene class over the module's gw_* surface (gallery/wasm/gallery.c).
// The same file serves the Node tests, the pages and exported TypeScript
// programs. Each scene gets its own module instance, so examples' static
// state never crosses scenes, exactly as each runner process starts fresh.

const ERRNO = {SUCCESS: 0, BADF: 8, INVAL: 28, NOSYS: 52, SPIPE: 70, NOTCAPABLE: 76};

function wasiImports(state) {
    const view = () => new DataView(state.memory.buffer);
    const decoder = new TextDecoder();
    const lines = {1: '', 2: ''};
    const known = {
        fd_write(fd, iovs, count, written) {
            const v = view();
            let total = 0;
            for (let i = 0; i < count; i++) {
                const at = v.getUint32(iovs + i * 8, true), n = v.getUint32(iovs + i * 8 + 4, true);
                if (fd === 1 || fd === 2) lines[fd] += decoder.decode(new Uint8Array(state.memory.buffer, at, n));
                total += n;
            }
            v.setUint32(written, total, true);
            for (const k of [1, 2]) {
                let nl;
                while ((nl = lines[k].indexOf('\n')) >= 0) { state.log(k, lines[k].slice(0, nl)); lines[k] = lines[k].slice(nl + 1); }
            }
            return fd === 1 || fd === 2 ? ERRNO.SUCCESS : ERRNO.BADF;
        },
        fd_fdstat_get(fd, out) {
            if (fd > 2) return ERRNO.BADF;
            const v = view();
            for (let i = 0; i < 24; i++) v.setUint8(out + i, 0);
            v.setUint8(out, 2);
            return ERRNO.SUCCESS;
        },
        fd_close: () => ERRNO.BADF,
        fd_seek: () => ERRNO.SPIPE,
        fd_read: () => ERRNO.BADF,
        fd_prestat_get: () => ERRNO.BADF,
        fd_prestat_dir_name: () => ERRNO.BADF,
        fd_fdstat_set_flags: () => ERRNO.NOSYS,
        path_open: () => ERRNO.NOTCAPABLE,
        proc_exit(code) { throw new Error(`argand: the module exited with status ${code}`); },
    };
    return new Proxy(known, {get: (target, name) => target[name] ?? (() => ERRNO.NOSYS)});
}

export async function compileArgand(bytes) {
    return WebAssembly.compile(bytes);
}

export const KEY = {
    ESCAPE: 0x110000, ENTER: 0x110001, TAB: 0x110002, BACKSPACE: 0x110003, INSERT: 0x110004, DELETE: 0x110005,
    HOME: 0x110006, END: 0x110007, PAGE_UP: 0x110008, PAGE_DOWN: 0x110009, UP: 0x11000a, DOWN: 0x11000b,
    LEFT: 0x11000c, RIGHT: 0x11000d, F1: 0x11000e,
};
export const MOD = {SHIFT: 1, ALT: 2, CONTROL: 4, SUPER: 8, META: 32};
export const BUTTON = {PRIMARY: 1, MIDDLE: 2, SECONDARY: 4};
export const POINTER = {MOVE: 0, DOWN: 1, UP: 2, CANCEL: 3};

const RESULT = ['ok', 'invalid argument', 'out of range', 'allocation failed', 'insufficient buffer', 'stale reference',
                'wrong phase', 'unsupported capability', 'transport failed', 'callback failed'];

// One rendered frame: four words per cell (see gw_render).
export class Frame {
    constructor(columns, rows, cells, timeUs) {
        this.columns = columns; this.rows = rows; this.cells = cells; this.timeUs = timeUs; this.clusters = new Map();
    }
    // [scalar, fg, bg] per cell as the runner's --dump writes it: style
    // "raw" stores every cell as is, "lead" writes a cell without a glyph of
    // its own as a space in its background.
    dump(style = 'raw') {
        const out = new Uint32Array(this.columns * this.rows * 3);
        for (let i = 0, n = this.columns * this.rows; i < n; i++) {
            const c = this.cells, flags = c[i * 4 + 3];
            const blank = style === 'lead' && (!(flags & 1) || (flags & 2));
            out[i * 3] = blank ? 32 : c[i * 4];
            out[i * 3 + 1] = blank ? c[i * 4 + 2] : c[i * 4 + 1];
            out[i * 3 + 2] = c[i * 4 + 2];
        }
        return out;
    }
    tsv(style = 'raw') {
        const d = this.dump(style), lines = [];
        for (let y = 0, i = 0; y < this.rows; y++)
            for (let x = 0; x < this.columns; x++, i += 3) {
                const flags = this.cells[i / 3 * 4 + 3], letters = style === 'lead' && (flags & 2) ? 0 : flags >>> 24 & 15;
                // How its letters look, only where they are not plain, after whether its glyph begins here.
                lines.push(`${x}\t${y}\t${d[i]}\t${d[i + 1]}\t${d[i + 2]}${letters ? `\t${flags & 2 ? 0 : 1}\t${letters}` : ''}`);
            }
        return lines.join('\n') + '\n';
    }
    text(x, y) {
        const i = (y * this.columns + x) * 4, flags = this.cells[i + 3];
        if (!(flags & 1)) return ' ';
        return flags & 4 ? this.clusters.get(y * this.columns + x) ?? String.fromCodePoint(this.cells[i]) : String.fromCodePoint(this.cells[i]);
    }
}

export class Scene {
    // A fresh module instance holding one scene of columns x rows. With
    // catalog set to a seed, the scene takes catalog commands
    // (catalog/), starts as the catalog's default world and has the size the catalog
    // resize op gives it.
    static async create(module, columns = 80, rows = 24, {log = () => {}, catalog = null} = {}) {
        const state = {memory: null, log};
        const instance = await WebAssembly.instantiate(module, {wasi_snapshot_preview1: wasiImports(state)});
        state.memory = instance.exports.memory;
        instance.exports._initialize();
        const handle = catalog === null ? instance.exports.gw_create(columns, rows) : instance.exports.gw_create_catalog(catalog);
        if (!handle) throw new Error('argand: scene setup failed');
        const scene = new Scene(instance.exports, handle);
        scene.catalog = catalog !== null;
        return scene;
    }

    constructor(exports, handle) {
        this.x = exports; this.handle = handle; this.encoder = new TextEncoder(); this.decoder = new TextDecoder();
    }

    bytes(pointer, length) { return new Uint8Array(this.x.memory.buffer, pointer, length); }
    cstring(pointer) {
        const m = new Uint8Array(this.x.memory.buffer);
        let end = pointer;
        while (m[end]) end++;
        return this.decoder.decode(m.subarray(pointer, end));
    }
    withText(text, call) {
        const data = typeof text === 'string' ? this.encoder.encode(text) : text;
        const at = this.x.gw_alloc(data.length);
        this.bytes(at, data.length).set(data);
        try { return call(at, data.length); } finally { this.x.gw_free(at); }
    }
    result(code) {
        if (!code) return {ok: true, error: ''};
        const why = this.cstring(this.x.gw_error(this.handle));
        return {ok: false, code, error: why || RESULT[code] || `result ${code}`};
    }
    textResult(pointer) { return this.decoder.decode(this.bytes(pointer, this.x.gw_length(this.handle)).slice()); }

    // One command object or an array (one transaction), as JSON text or a value.
    command(command) {
        const json = typeof command === 'string' ? command : JSON.stringify(command);
        const run = this.catalog ? this.x.gw_catalog_command : this.x.gw_command;
        return this.result(this.withText(json, (at, n) => run(this.handle, at, n)));
    }
    advance(timeUs, {reduced = false} = {}) { return this.result(this.x.gw_advance(this.handle, timeUs, reduced ? 1 : 0)); }
    get time() { return this.x.gw_time(this.handle); }
    get columns() { return this.x.gw_columns(this.handle); }
    get rows() { return this.x.gw_rows(this.handle); }
    resize(columns, rows) { return this.result(this.x.gw_resize(this.handle, columns, rows)); }
    render() {
        const r = this.result(this.x.gw_render(this.handle));
        if (!r.ok) throw new Error(`argand: render failed: ${r.error}`);
        const columns = this.columns, rows = this.rows;
        const cells = new Uint32Array(this.x.memory.buffer, this.x.gw_cells(this.handle), columns * rows * 4).slice();
        const frame = new Frame(columns, rows, cells, this.time);
        for (let i = 0; i < columns * rows; i++)
            if (cells[i * 4 + 3] & 4) frame.clusters.set(i, this.glyph(i % columns, Math.floor(i / columns)));
        return frame;
    }
    glyph(x, y) { return this.textResult(this.x.gw_glyph(this.handle, x, y)); }
    get consumed() { return !!this.x.gw_consumed(this.handle); }
    // The text the last input copied or cut ('' for none); copy, cut and select all ('copy', 'cut', 'all') for what has the
    // focus; whether a paste would go into something; and the frame's links where they have changed since they were last
    // asked for, else null (links.mjs).
    get copied() { return this.textResult(this.x.gw_copied(this.handle)); }
    clipboard(kind) { return this.result(this.x.gw_clipboard(this.handle, ['copy', 'cut', 'all'].indexOf(kind))); }
    get takesText() { return !!this.x.gw_takes_text(this.handle); }
    links() {
        const at = this.x.gw_links(this.handle);
        return at ? this.bytes(at, this.x.gw_length(this.handle)).slice() : null;
    }
    key(key, modifiers = 0, state = 0) { return this.result(this.x.gw_key(this.handle, key, modifiers, state)); }
    text(text, {paste = false} = {}) {
        return this.result(this.withText(text, (at, n) => this.x.gw_text(this.handle, at, n, paste ? 1 : 0)));
    }
    pointer(kind, x, y, button = 0, pressed = 0, modifiers = 0) {
        return this.result(this.x.gw_pointer(this.handle, kind, x | 0, y | 0, button, pressed, modifiers));
    }
    wheel(x, y, dx, dy, modifiers = 0) { return this.result(this.x.gw_wheel(this.handle, x | 0, y | 0, dx | 0, dy | 0, modifiers)); }
    focus(gained) { return this.result(this.x.gw_focus(this.handle, gained ? 1 : 0)); }
    info() { return JSON.parse(this.textResult(this.x.gw_info(this.handle)) || 'null'); }
    help() { return JSON.parse(this.textResult(this.x.gw_help(this.handle)) || 'null'); }
    snapshot() { return this.textResult(this.x.gw_snapshot(this.handle)); }
    restore(snapshot) { return this.result(this.withText(snapshot, (at, n) => this.x.gw_restore(this.handle, at, n))); }
    destroy() { if (this.handle) this.x.gw_destroy(this.handle); this.handle = 0; }
}

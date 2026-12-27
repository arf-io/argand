// Several terminals on one canvas, with WebGL2: each a grid of cells of its own size, at a place of its own, drawn one over
// another. Nothing but cells is drawn here: what is in them comes from the programs, put together by the SDK's composer as
// in any terminal. A grid's cells stay on the graphics card, and only those that changed are sent.
import {fontOf, lettersOf, paintGeometric, paintLines} from './glyphs.mjs';

const FONT = 'ui-monospace, "SF Mono", "Cascadia Mono", Menlo, Consolas, "DejaVu Sans Mono", monospace';

const VERTEX = `#version 300 es
precision highp float;
uniform vec2 canvas;
uniform vec4 rect;            // left, top, right, bottom, in device pixels from the canvas's top left
out vec2 at;
void main() {
    at = mix(rect.xy, rect.zw, vec2(gl_VertexID & 1, gl_VertexID >> 1));
    gl_Position = vec4(at.x / canvas.x * 2.0 - 1.0, 1.0 - at.y / canvas.y * 2.0, 0.0, 1.0);
}`;
const CELLS = `#version 300 es
precision highp float;
precision highp int;
precision highp usampler2D;
uniform usampler2D cells;     // per cell: its glyph's place in the atlas plus one (the top bit marks a colour glyph), ink, paper, flags
uniform sampler2D atlas;      // each glyph two cells wide: coverage in alpha, and a colour glyph's own colours
uniform vec2 origin;          // where the grid's top left cell is
uniform vec2 cell;
uniform ivec2 grid;
uniform int across;
uniform vec3 ground;
uniform float shown;          // 0 the ground, 1 the cells
uniform float alpha;
in vec2 at;
out vec4 color;
vec3 paint(uint c) { return vec3(float((c >> 16) & 255u), float((c >> 8) & 255u), float(c & 255u)) / 255.0; }
void main() {
    vec2 px = at - origin;
    ivec2 here = clamp(ivec2(floor(px / cell)), ivec2(0), grid - 1);
    uvec4 c = texelFetch(cells, here, 0), lead = c;
    vec2 local = px - vec2(here) * cell;
    if ((c.w & 2u) != 0u && here.x > 0) { lead = texelFetch(cells, here - ivec2(1, 0), 0); local.x += cell.x; }
    vec3 ink = paint(lead.y);
    float over = 0.0;
    uint slot = lead.x & 0x7fffffffu;
    if (slot != 0u) {
        int s = int(slot) - 1;
        vec4 glyph = texelFetch(atlas, ivec2(vec2(float(s % across) * 2.0 * cell.x, float(s / across) * cell.y) + floor(local)), 0);
        if ((lead.x & 0x80000000u) != 0u) ink = glyph.rgb;
        over = glyph.a;
    }
    color = vec4(mix(ground, mix(paint(c.z), ink, over), shown) * alpha, alpha);
}`;

const even = v => Math.max(2, 2 * Math.round(v / 2));

// Every glyph of one cell size, drawn the first time it is seen.
class Atlas {
    constructor(gl, width) {
        this.gl = gl; this.w = width; this.h = width * 2;
        this.ink = new OffscreenCanvas(2 * this.w, this.h).getContext('2d', {willReadFrequently: true});
        this.make();
    }
    make() {
        const {gl, w, h} = this;
        const limit = Math.min(2048, gl.getParameter(gl.MAX_TEXTURE_SIZE));
        this.across = Math.max(1, Math.floor(limit / (2 * w)));
        const down = Math.max(1, Math.floor(limit / h));
        this.capacity = this.across * down;
        this.places = new Map();
        this.texture = texture(gl, gl.RGBA8, this.across * 2 * w, down * h);
    }
    // Place plus one, with the top bit set for a colour glyph; 0 for an empty cell; -1 when there is no room left.
    place(scalar, flags, text) {
        const letters = lettersOf(flags);
        if (!(flags & 1) || (flags & 2) || (scalar === 32 && !(letters & 12))) return 0;
        const columns = Math.max(1, (flags >> 8) & 255), key = text === undefined ? (scalar * 4 + columns) * 16 + letters : `${columns}:${letters}:${text}`;
        let at = this.places.get(key);
        if (at !== undefined) return at;
        if (this.places.size >= this.capacity) return -1;
        at = this.places.size + 1;
        const {gl, ink, w, h} = this, s = at - 1;
        ink.clearRect(0, 0, 2 * w, h);
        ink.fillStyle = '#ffffff';
        ink.globalAlpha = 1;
        if (text !== undefined || !paintGeometric(ink, scalar, 0, 0, w, h)) {
            ink.font = fontOf(letters, Math.round(h * 0.7), FONT);
            ink.textAlign = 'center';
            ink.textBaseline = 'middle';
            ink.fillText(text ?? String.fromCodePoint(scalar), (w * columns) / 2, h / 2 + h * 0.03);
        }
        paintLines(ink, letters, 0, 0, w * columns, h);
        const {data} = ink.getImageData(0, 0, 2 * w, h);
        let colour = false;
        for (let k = 0; k < data.length && !colour; k += 4)
            colour = data[k + 3] > 32 && (Math.abs(data[k] - data[k + 1]) > 24 || Math.abs(data[k + 1] - data[k + 2]) > 24);
        gl.activeTexture(gl.TEXTURE0);
        gl.bindTexture(gl.TEXTURE_2D, this.texture);
        gl.texSubImage2D(gl.TEXTURE_2D, 0, (s % this.across) * 2 * w, Math.floor(s / this.across) * h, 2 * w, h, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array(data.buffer));
        if (colour) at = (at | 0x80000000) >>> 0;
        this.places.set(key, at);
        return at;
    }
}

function texture(gl, format, width, height, filter = gl.NEAREST) {
    const t = gl.createTexture();
    gl.activeTexture(gl.TEXTURE0);
    gl.bindTexture(gl.TEXTURE_2D, t);
    for (const p of [gl.TEXTURE_MIN_FILTER, gl.TEXTURE_MAG_FILTER]) gl.texParameteri(gl.TEXTURE_2D, p, filter);
    for (const p of [gl.TEXTURE_WRAP_S, gl.TEXTURE_WRAP_T]) gl.texParameteri(gl.TEXTURE_2D, p, gl.CLAMP_TO_EDGE);
    gl.texStorage2D(gl.TEXTURE_2D, 1, format, width, height);
    return t;
}

// A terminal's cells, kept on the GPU.
export class CellLayer {
    constructor(owner) {
        this.owner = owner; this.columns = 0; this.rows = 0; this.width = 0;
        this.counts = {cells: 0, bytes: 0};          // since the last time somebody asked
        owner.grids.add(this);
    }
    // Device pixels a column; a row is twice that.
    setCell(width) {
        if (width === this.width) return;
        this.width = width;
        if (this.columns) this.replace();
    }
    size(columns, rows) {
        const {gl} = this.owner, n = columns * rows;
        if (this.texture) gl.deleteTexture(this.texture);
        this.columns = columns; this.rows = rows;
        this.data = new Uint32Array(n * 4); this.scalars = new Uint32Array(n); this.texts = new Map();
        this.texture = texture(gl, gl.RGBA32UI, columns, rows);
    }
    // change: what App.change gives: the grid's size, runs of changed cells [row, first, after the last, ...], their
    // words one run after another, and the texts of those that are more than one scalar by their index in the grid.
    apply(change) {
        if (change.columns !== this.columns || change.rows !== this.rows) this.size(change.columns, change.rows);
        const {runs, words, texts} = change, {data, scalars} = this, atlas = this.owner.atlas(this.width);
        let from = 0, full = false;
        for (let r = 0; r < runs.length; r += 3) {
            const y = runs[r];
            for (let i = y * this.columns + runs[r + 1], end = y * this.columns + runs[r + 2]; i < end; i++, from += 4) {
                const flags = words[from + 3], k = i * 4;
                scalars[i] = words[from];
                let text;
                if (flags & 4) { text = texts.get(i); this.texts.set(i, text); } else if (this.texts.size) this.texts.delete(i);
                const at = atlas.place(words[from], flags, text);
                if (at < 0) full = true;
                data[k] = at < 0 ? 0 : at;
                data[k + 1] = words[from + 1];
                data[k + 2] = words[from + 2];
                data[k + 3] = flags;
            }
        }
        this.counts.cells += from / 4;
        if (full) { this.owner.renew(this.width); return; }
        // Runs under one another go up together where that sends little that did not change.
        let box = null;
        const send = () => { if (box) this.upload(box.x0, box.y0, box.x1, box.y1); };
        for (let r = 0; r < runs.length; r += 3) {
            const y = runs[r], x0 = runs[r + 1], x1 = runs[r + 2];
            if (box && y === box.y1) {
                const a = Math.min(box.x0, x0), b = Math.max(box.x1, x1), sum = box.sum + x1 - x0;
                if ((b - a) * (y + 1 - box.y0) <= sum * 1.4 + 16) { box = {x0: a, x1: b, y0: box.y0, y1: y + 1, sum}; continue; }
            }
            send();
            box = {x0, x1, y0: y, y1: y + 1, sum: x1 - x0};
        }
        send();
    }
    upload(x0, y0, x1, y1) {
        const {gl} = this.owner;
        gl.activeTexture(gl.TEXTURE0);
        gl.bindTexture(gl.TEXTURE_2D, this.texture);
        gl.pixelStorei(gl.UNPACK_ROW_LENGTH, this.columns);
        gl.texSubImage2D(gl.TEXTURE_2D, 0, x0, y0, x1 - x0, y1 - y0, gl.RGBA_INTEGER, gl.UNSIGNED_INT, this.data, (y0 * this.columns + x0) * 4);
        gl.pixelStorei(gl.UNPACK_ROW_LENGTH, 0);
        this.counts.bytes += (x1 - x0) * (y1 - y0) * 16;
    }
    // Every glyph placed again: the atlas was begun anew, the cell has another size, or the GPU was lost.
    replace() {
        const atlas = this.owner.atlas(this.width);
        for (let i = 0; i < this.scalars.length; i++) {
            const at = atlas.place(this.scalars[i], this.data[i * 4 + 3], this.texts.get(i));
            this.data[i * 4] = at < 0 ? 0 : at;       // more glyphs than an atlas holds: those that fit are shown
        }
        this.upload(0, 0, this.columns, this.rows);
    }
    remove() {
        if (this.texture) this.owner.gl.deleteTexture(this.texture);
        this.owner.grids.delete(this);
    }
}

export class LayerCanvas {
    // null where the browser has no WebGL2.
    static create(canvas) {
        const gl = canvas.getContext('webgl2', {alpha: false, antialias: false, depth: false, stencil: false, premultipliedAlpha: false,
                                                preserveDrawingBuffer: false});
        if (!gl || typeof OffscreenCanvas === 'undefined') return null;
        try { return new LayerCanvas(canvas, gl); } catch (error) { console.warn('argand: the terminals are drawn without WebGL2:', error); return null; }
    }

    constructor(canvas, gl) {
        this.canvas = canvas; this.gl = gl; this.grids = new Set(); this.calls = 0;
        this.setup();
        canvas.addEventListener('webglcontextlost', event => { event.preventDefault(); this.lost = true; });
        canvas.addEventListener('webglcontextrestored', () => {
            this.lost = false;
            this.setup();
            for (const grid of this.grids) if (grid.columns) { grid.texture = texture(this.gl, this.gl.RGBA32UI, grid.columns, grid.rows); grid.replace(); }
            this.onrestored?.();
        });
    }

    setup() {
        const gl = this.gl, program = gl.createProgram();
        const parts = [[gl.VERTEX_SHADER, VERTEX], [gl.FRAGMENT_SHADER, CELLS]].map(([type, source]) => {
            const s = gl.createShader(type);
            gl.shaderSource(s, source);
            gl.compileShader(s);
            gl.attachShader(program, s);
            return s;
        });
        gl.linkProgram(program);
        if (!gl.getProgramParameter(program, gl.LINK_STATUS)) throw new Error(`${gl.getProgramInfoLog(program)} ${parts.map(s => gl.getShaderInfoLog(s)).join(' ')}`);
        this.program = program;
        this.u = Object.fromEntries(['canvas', 'rect', 'cells', 'atlas', 'origin', 'cell', 'grid', 'across', 'ground', 'shown', 'alpha']
            .map(name => [name, gl.getUniformLocation(program, name)]));
        this.atlases = new Map();
        this.empty = gl.createVertexArray();
        gl.pixelStorei(gl.UNPACK_ALIGNMENT, 1);
        gl.pixelStorei(gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL, false);
    }

    atlas(width) {
        let atlas = this.atlases.get(width);
        if (!atlas) { atlas = new Atlas(this.gl, width); this.atlases.set(width, atlas); }
        return atlas;
    }
    // The atlas of that cell size is full: begun anew with what its grids show now.
    renew(width) {
        const atlas = this.atlases.get(width);
        this.gl.deleteTexture(atlas.texture);
        atlas.make();
        for (const grid of this.grids) if (grid.width === width && grid.columns) grid.replace();
    }
    // Atlases of sizes no grid has any more.
    tidy() {
        const sizes = new Set([...this.grids].map(g => g.width));
        for (const [width, atlas] of this.atlases) if (!sizes.has(width)) { this.gl.deleteTexture(atlas.texture); this.atlases.delete(width); }
    }

    resize(width, height) {
        if (this.canvas.width === width && this.canvas.height === height) return;
        this.canvas.width = width; this.canvas.height = height;
    }

    // One picture: [{grid, x, y, seen, shown, ground}], the furthest away first. seen: how much of what is behind it a
    // grid covers; shown: how far its cells have come out of the ground.
    draw(list) {
        if (this.lost) return;
        const {gl, u} = this, {width, height} = this.canvas;
        this.calls = 0;
        gl.viewport(0, 0, width, height);
        gl.clearColor(0, 0, 0, 1);
        gl.clear(gl.COLOR_BUFFER_BIT);
        gl.useProgram(this.program);
        gl.bindVertexArray(this.empty);
        gl.enable(gl.BLEND);
        gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
        gl.uniform2f(u.canvas, width, height);
        gl.uniform1i(u.cells, 0);
        gl.uniform1i(u.atlas, 1);
        for (const {grid, x, y, seen = 1, shown = 1, ground = [0, 0, 0]} of list) {
            if (!grid.columns || seen <= 0) continue;
            const atlas = this.atlas(grid.width), w = grid.width, h = w * 2;
            gl.activeTexture(gl.TEXTURE0); gl.bindTexture(gl.TEXTURE_2D, grid.texture);
            gl.activeTexture(gl.TEXTURE1); gl.bindTexture(gl.TEXTURE_2D, atlas.texture);
            gl.uniform4f(u.rect, x, y, x + grid.columns * w, y + grid.rows * h);
            gl.uniform2f(u.origin, x, y);
            gl.uniform2f(u.cell, w, h);
            gl.uniform2i(u.grid, grid.columns, grid.rows);
            gl.uniform1i(u.across, atlas.across);
            gl.uniform3fv(u.ground, ground);
            gl.uniform1f(u.shown, shown);
            gl.uniform1f(u.alpha, seen);
            gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
            this.calls++;
        }
    }
}

// A cell's width in device pixels for a width asked for in CSS pixels. Even, so that half a cell and a quarter of a row
// are whole pixels and braille and block glyphs come out evenly.
export const cellPixels = (css, pixel) => even(css * pixel);

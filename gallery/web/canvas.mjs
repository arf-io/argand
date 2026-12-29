// A frame on a canvas: every cell's background, then its glyph, at a whole
// number of device pixels per cell so edges stay crisp at any device pixel
// ratio. Braille, blocks and box drawing are cell geometry (glyphs.mjs);
// other glyphs use the monospace font stack, centred in their cells.
//
// Where the browser has WebGL2 the GPU paints the frame: the cells go up as
// one small texture each frame, each glyph is drawn once into an atlas, and
// one draw call paints every cell. A frame that changed nothing is not drawn
// at all. Elsewhere, or with {renderer: '2d'}, a 2D canvas paints the cells
// that changed.
import {fontOf, lettersOf, paintGeometric, paintLines} from './glyphs.mjs';

export const FONT = 'ui-monospace, "SF Mono", "Cascadia Mono", Menlo, Consolas, "DejaVu Sans Mono", monospace';
const hex = new Map();
const css = rgb => {
    let s = hex.get(rgb);
    if (!s) { s = '#' + rgb.toString(16).padStart(6, '0'); if (hex.size < 65536) hex.set(rgb, s); }
    return s;
};

class Canvas2DCells {
    constructor(canvas, {cellWidth = 8} = {}) {
        this.canvas = canvas;
        this.ctx = canvas.getContext('2d', {alpha: false});
        this.cellWidth = cellWidth;
        this.previous = null;
        this.frame = null;
    }

    // CSS pixels per cell column; rows are twice as tall.
    setCellWidth(css) {
        if (css !== this.cellWidth) { this.cellWidth = css; this.previous = null; if (this.frame) this.draw(this.frame); }
    }

    layout(columns, rows) {
        const dpr = window.devicePixelRatio || 1;
        const w = Math.max(2, Math.round(this.cellWidth * dpr)), h = w * 2;
        const width = columns * w, height = rows * h;
        if (this.canvas.width !== width || this.canvas.height !== height || this.w !== w || this.dpr !== dpr) {
            this.canvas.width = width;
            this.canvas.height = height;
            this.canvas.style.width = `${width / dpr}px`;
            this.canvas.style.height = `${height / dpr}px`;
            this.previous = null;
        }
        this.w = w; this.h = h; this.dpr = dpr;
    }

    draw(frame) {
        this.frame = frame;
        this.layout(frame.columns, frame.rows);
        const {ctx, w, h} = this, c = frame.cells, p = this.previous;
        const n = frame.columns * frame.rows;
        let changed = 0;
        if (p && p.length === c.length) for (let i = 0; i < c.length; i += 4)
            if (c[i] !== p[i] || c[i + 1] !== p[i + 1] || c[i + 2] !== p[i + 2] || c[i + 3] !== p[i + 3]) changed++;
        const full = !p || p.length !== c.length || changed > n * 0.35;
        ctx.font = `${Math.round(h * 0.7)}px ${FONT}`;
        ctx.textAlign = 'center';
        ctx.textBaseline = 'middle';
        if (full) {
            for (let y = 0; y < frame.rows; y++) {
                let x = 0;
                while (x < frame.columns) {
                    const bg = c[(y * frame.columns + x) * 4 + 2];
                    let end = x + 1;
                    while (end < frame.columns && c[(y * frame.columns + end) * 4 + 2] === bg) end++;
                    ctx.fillStyle = css(bg);
                    ctx.fillRect(x * w, y * h, (end - x) * w, h);
                    x = end;
                }
            }
            for (let i = 0; i < n; i++) this.glyph(frame, i);
        } else if (changed) {
            for (let i = 0; i < n; i++) {
                const k = i * 4;
                if (c[k] === p[k] && c[k + 1] === p[k + 1] && c[k + 2] === p[k + 2] && c[k + 3] === p[k + 3]) continue;
                const x = (i % frame.columns) * w, y = Math.floor(i / frame.columns) * h;
                ctx.save();
                ctx.beginPath();
                ctx.rect(x, y, w, h);
                ctx.clip();
                ctx.fillStyle = css(c[k + 2]);
                ctx.fillRect(x, y, w, h);
                this.glyph(frame, i);
                ctx.restore();
            }
        }
        this.previous = c;
    }

    glyph(frame, i) {
        const c = frame.cells, k = i * 4, flags = c[k + 3], letters = lettersOf(flags);
        if (!(flags & 1) || (flags & 2) || (c[k] === 32 && !(letters & 12))) return;
        const {ctx, w, h} = this;
        const x = (i % frame.columns) * w, y = Math.floor(i / frame.columns) * h;
        const columns = Math.max(1, (flags >> 8) & 255);
        ctx.fillStyle = css(c[k + 1]);
        if ((flags & 4) || !paintGeometric(ctx, c[k], x, y, w, h)) {
            const text = flags & 4 ? frame.clusters.get(i) ?? String.fromCodePoint(c[k]) : String.fromCodePoint(c[k]);
            const plain = ctx.font;
            if (letters & 3) ctx.font = fontOf(letters, Math.round(h * 0.7), FONT);
            ctx.fillText(text, x + (w * columns) / 2, y + h / 2 + h * 0.03);
            if (letters & 3) ctx.font = plain;
        }
        paintLines(ctx, letters, x, y, w * columns, h);
    }

    // The cell under a client point (CSS pixels), clamped to the frame.
    cellAt(clientX, clientY) {
        const r = this.canvas.getBoundingClientRect();
        const columns = this.frame?.columns ?? 1, rows = this.frame?.rows ?? 1;
        const x = Math.floor(((clientX - r.left) * columns) / r.width), y = Math.floor(((clientY - r.top) * rows) / r.height);
        return {x: Math.min(columns - 1, Math.max(0, x)), y: Math.min(rows - 1, Math.max(0, y)),
                inside: clientX >= r.left && clientX < r.right && clientY >= r.top && clientY < r.bottom};
    }
}

const VERTEX = `#version 300 es
void main() {
    // One triangle that covers the whole canvas.
    gl_Position = vec4(float((gl_VertexID & 1) * 4 - 1), float((gl_VertexID >> 1) * 4 - 1), 0.0, 1.0);
}`;

const FRAGMENT = `#version 300 es
precision highp float;
precision highp int;
precision highp usampler2D;
uniform usampler2D cells;     // per cell: scalar, foreground, background, flags (as the program wrote them)
uniform usampler2D slots;     // per cell: its glyph's place in the atlas, plus one (zero for none); the top bit marks a colour glyph
uniform sampler2D atlas;      // each glyph two cells wide: coverage in alpha, and a colour glyph's own colours
uniform vec2 cell;            // device pixels per cell
uniform ivec2 grid;           // columns and rows
uniform int across;           // atlas places per row
out vec4 color;

vec3 rgb(uint c) { return vec3(float((c >> 16) & 255u), float((c >> 8) & 255u), float(c & 255u)) / 255.0; }

void main() {
    vec2 px = vec2(gl_FragCoord.x, float(grid.y) * cell.y - gl_FragCoord.y);
    ivec2 at = clamp(ivec2(floor(px / cell)), ivec2(0), grid - 1);
    uvec4 here = texelFetch(cells, at, 0);
    vec2 local = px - vec2(at) * cell;
    ivec2 lead = at;
    if ((here.w & 2u) != 0u && at.x > 0) { lead.x -= 1; local.x += cell.x; }
    uint raw = texelFetch(slots, lead, 0).r;
    uint slot = raw & 0x7fffffffu;
    vec4 glyph = vec4(0.0);
    if (slot != 0u) {
        int s = int(slot) - 1;
        vec2 origin = vec2(float(s % across) * 2.0 * cell.x, float(s / across) * cell.y);
        glyph = texelFetch(atlas, ivec2(origin + local), 0);
    }
    // A colour glyph (an emoji) shows its own colours, as the 2D canvas shows it; any other takes the foreground.
    vec3 ink = (raw & 0x80000000u) != 0u ? glyph.rgb : rgb(texelFetch(cells, lead, 0).y);
    color = vec4(mix(rgb(here.z), ink, glyph.a), 1.0);
}`;

class WebGLCells {
    static create(canvas, options) {
        const gl = canvas.getContext('webgl2', {alpha: false, antialias: false, depth: false, stencil: false,
                                                 premultipliedAlpha: false, preserveDrawingBuffer: false});
        if (!gl) return null;
        try { return new WebGLCells(canvas, gl, options); } catch (error) { console.warn('argand: WebGL2 presenter unavailable:', error); return null; }
    }

    constructor(canvas, gl, {cellWidth = 8} = {}) {
        this.canvas = canvas;
        this.gl = gl;
        this.cellWidth = cellWidth;
        this.previous = null;
        this.frame = null;
        this.scratch = document.createElement('canvas');
        this.ink = this.scratch.getContext('2d', {willReadFrequently: true});
        this.setup();
        canvas.addEventListener('webglcontextlost', e => { e.preventDefault(); this.lost = true; });
        canvas.addEventListener('webglcontextrestored', () => { this.lost = false; this.setup(); this.previous = null; if (this.frame) this.draw(this.frame); });
    }

    setup() {
        const gl = this.gl;
        const shader = (type, source) => {
            const s = gl.createShader(type);
            gl.shaderSource(s, source);
            gl.compileShader(s);
            if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(s));
            return s;
        };
        const program = gl.createProgram();
        gl.attachShader(program, shader(gl.VERTEX_SHADER, VERTEX));
        gl.attachShader(program, shader(gl.FRAGMENT_SHADER, FRAGMENT));
        gl.linkProgram(program);
        if (!gl.getProgramParameter(program, gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(program));
        gl.useProgram(program);
        this.program = program;
        this.vao = gl.createVertexArray();
        gl.bindVertexArray(this.vao);
        const texture = unit => {
            const t = gl.createTexture();
            gl.activeTexture(gl.TEXTURE0 + unit);
            gl.bindTexture(gl.TEXTURE_2D, t);
            for (const p of [gl.TEXTURE_MIN_FILTER, gl.TEXTURE_MAG_FILTER]) gl.texParameteri(gl.TEXTURE_2D, p, gl.NEAREST);
            for (const p of [gl.TEXTURE_WRAP_S, gl.TEXTURE_WRAP_T]) gl.texParameteri(gl.TEXTURE_2D, p, gl.CLAMP_TO_EDGE);
            return t;
        };
        this.cellsTexture = texture(0);
        this.slotsTexture = texture(1);
        this.atlasTexture = texture(2);
        this.uniforms = {};
        for (const name of ['cells', 'slots', 'atlas', 'cell', 'grid', 'across']) this.uniforms[name] = gl.getUniformLocation(program, name);
        gl.uniform1i(this.uniforms.cells, 0);
        gl.uniform1i(this.uniforms.slots, 1);
        gl.uniform1i(this.uniforms.atlas, 2);
        gl.pixelStorei(gl.UNPACK_ALIGNMENT, 1);
        gl.pixelStorei(gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL, false);
        this.gridSize = null;
        this.atlasCell = null;
    }

    setCellWidth(css) {
        if (css !== this.cellWidth) { this.cellWidth = css; this.previous = null; if (this.frame) this.draw(this.frame); }
    }

    layout(columns, rows) {
        const dpr = window.devicePixelRatio || 1;
        const w = Math.max(2, Math.round(this.cellWidth * dpr)), h = w * 2;
        const width = columns * w, height = rows * h;
        if (this.canvas.width !== width || this.canvas.height !== height || this.w !== w || this.dpr !== dpr) {
            this.canvas.width = width;
            this.canvas.height = height;
            this.canvas.style.width = `${width / dpr}px`;
            this.canvas.style.height = `${height / dpr}px`;
            this.previous = null;
        }
        this.w = w; this.h = h; this.dpr = dpr;
    }

    // An empty atlas for glyphs of this cell size: places two cells wide, as many as one texture holds.
    resetAtlas() {
        const gl = this.gl, {w, h} = this;
        const limit = Math.min(2048, gl.getParameter(gl.MAX_TEXTURE_SIZE));
        this.across = Math.max(1, Math.floor(limit / (2 * w)));
        const down = Math.max(1, Math.floor(limit / h));
        this.capacity = this.across * down;
        this.places = new Map();
        gl.activeTexture(gl.TEXTURE2);
        gl.bindTexture(gl.TEXTURE_2D, this.atlasTexture);
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, this.across * 2 * w, down * h, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
        this.scratch.width = 2 * w;
        this.scratch.height = h;
        this.atlasCell = `${w}x${h}`;
        this.slots = null;
    }

    // The glyph's place in the atlas, drawn there the first time it is seen; 0 for a cell without one.
    place(frame, i) {
        const c = frame.cells, k = i * 4, flags = c[k + 3], letters = lettersOf(flags);
        if (!(flags & 1) || (flags & 2) || (c[k] === 32 && !(letters & 12))) return 0;
        const columns = Math.max(1, (flags >> 8) & 255);
        const text = flags & 4 ? frame.clusters.get(i) ?? String.fromCodePoint(c[k]) : null;
        const key = text === null ? (c[k] * 4 + columns) * 16 + letters : `${columns}:${letters}:${text}`;
        let at = this.places.get(key);
        if (at !== undefined) return at;
        if (this.places.size >= this.capacity) return -1;
        at = this.places.size + 1;
        const {ink, w, h} = this;
        ink.setTransform(1, 0, 0, 1, 0, 0);
        ink.globalAlpha = 1;
        ink.clearRect(0, 0, 2 * w, h);
        ink.fillStyle = '#ffffff';
        if (text !== null || !paintGeometric(ink, c[k], 0, 0, w, h)) {
            ink.globalAlpha = 1;
            ink.font = fontOf(letters, Math.round(h * 0.7), FONT);
            ink.textAlign = 'center';
            ink.textBaseline = 'middle';
            ink.fillText(text ?? String.fromCodePoint(c[k]), (w * columns) / 2, h / 2 + h * 0.03);
        }
        paintLines(ink, letters, 0, 0, w * columns, h);
        // Drawn in white, a glyph with any other colour in it is a colour glyph.
        const pixels = ink.getImageData(0, 0, 2 * w, h).data;
        let colour = false;
        for (let k = 0; k < pixels.length && !colour; k += 4)
            colour = pixels[k + 3] > 32 && (Math.abs(pixels[k] - pixels[k + 1]) > 24 || Math.abs(pixels[k + 1] - pixels[k + 2]) > 24);
        const gl = this.gl, s = at - 1;
        gl.activeTexture(gl.TEXTURE2);
        gl.bindTexture(gl.TEXTURE_2D, this.atlasTexture);
        gl.texSubImage2D(gl.TEXTURE_2D, 0, (s % this.across) * 2 * w, Math.floor(s / this.across) * h, gl.RGBA, gl.UNSIGNED_BYTE, this.scratch);
        if (colour) at = (at | 0x80000000) >>> 0;
        this.places.set(key, at);
        return at;
    }

    draw(frame) {
        this.frame = frame;
        if (this.lost) return;
        this.layout(frame.columns, frame.rows);
        const gl = this.gl, c = frame.cells, n = frame.columns * frame.rows;
        if (this.atlasCell !== `${this.w}x${this.h}`) this.resetAtlas();
        let p = this.previous;
        if (!p || p.length !== c.length || !this.slots || this.slots.length !== n) {
            p = null;
            this.slots = new Uint32Array(n);
        }
        // The glyphs of the cells that changed; when the atlas is full it starts again, and every cell with it.
        let changed = 0;
        for (let pass = 0; pass < 2; pass++) {
            let full = false;
            for (let i = 0; i < n; i++) {
                const k = i * 4;
                if (p && c[k] === p[k] && c[k + 1] === p[k + 1] && c[k + 2] === p[k + 2] && c[k + 3] === p[k + 3] &&
                    !(c[k + 3] & 4)) continue;
                changed++;
                const at = this.place(frame, i);
                if (at < 0) { full = true; break; }
                this.slots[i] = at;
            }
            // A frame with more glyphs than the atlas holds keeps those it placed.
            if (!full || pass === 1) break;
            this.resetAtlas();
            this.slots = new Uint32Array(n);
            p = null;
            changed = 0;
        }
        this.previous = c;
        if (!changed && this.drawn) return;
        if (this.gridSize !== `${frame.columns}x${frame.rows}`) {
            gl.activeTexture(gl.TEXTURE0);
            gl.bindTexture(gl.TEXTURE_2D, this.cellsTexture);
            gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA32UI, frame.columns, frame.rows, 0, gl.RGBA_INTEGER, gl.UNSIGNED_INT, null);
            gl.activeTexture(gl.TEXTURE1);
            gl.bindTexture(gl.TEXTURE_2D, this.slotsTexture);
            gl.texImage2D(gl.TEXTURE_2D, 0, gl.R32UI, frame.columns, frame.rows, 0, gl.RED_INTEGER, gl.UNSIGNED_INT, null);
            this.gridSize = `${frame.columns}x${frame.rows}`;
        }
        gl.activeTexture(gl.TEXTURE0);
        gl.bindTexture(gl.TEXTURE_2D, this.cellsTexture);
        gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, frame.columns, frame.rows, gl.RGBA_INTEGER, gl.UNSIGNED_INT, c);
        gl.activeTexture(gl.TEXTURE1);
        gl.bindTexture(gl.TEXTURE_2D, this.slotsTexture);
        gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, frame.columns, frame.rows, gl.RED_INTEGER, gl.UNSIGNED_INT, this.slots);
        gl.useProgram(this.program);
        gl.bindVertexArray(this.vao);
        gl.uniform2f(this.uniforms.cell, this.w, this.h);
        gl.uniform2i(this.uniforms.grid, frame.columns, frame.rows);
        gl.uniform1i(this.uniforms.across, this.across);
        gl.viewport(0, 0, this.canvas.width, this.canvas.height);
        gl.drawArrays(gl.TRIANGLES, 0, 3);
        this.drawn = true;
    }

    cellAt(clientX, clientY) { return Canvas2DCells.prototype.cellAt.call(this, clientX, clientY); }
}

// The presenter a page uses: the GPU's where it can, otherwise the 2D canvas's.
export class CellCanvas {
    constructor(canvas, options = {}) {
        // ?renderer=2d in the page's address asks for the 2D canvas, for comparison.
        const asked = options.renderer ?? (typeof location !== 'undefined' ? new URLSearchParams(location.search).get('renderer') : null);
        const gpu = asked !== '2d' && typeof WebGL2RenderingContext !== 'undefined' ? WebGLCells.create(canvas, options) : null;
        return gpu ?? new Canvas2DCells(canvas, options);
    }
}

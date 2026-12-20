// The browser's graphics processor for the SDK's shaders and models (ArgandShaderPainter in argand/shader.h): WebGL 2 on a
// canvas that is never shown. What is drawn is read back, and the program that asked makes characters of it.
//
// The header that gives a source Shadertoy's names and the noise in its channels are shadyterm's
// (https://github.com/arf-io/shadyterm), by DLV, Apache-2.0. The native one is src/gpu_gl.c, with the same shaders.

const NOISE = 256;
const EVERYWHERE = `#version 300 es
void main() {
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
`;
const HEADER = `#version 300 es
precision highp float;
precision highp int;
precision highp sampler2D;
uniform vec3 iResolution;
uniform float iTime;
uniform float iTimeDelta;
uniform float iFrameRate;
uniform int iFrame;
uniform float iChannelTime[4];
uniform vec3 iChannelResolution[4];
uniform vec4 iMouse;
uniform vec4 iDate;
uniform float iSampleRate;
uniform sampler2D iChannel0;
uniform sampler2D iChannel1;
uniform sampler2D iChannel2;
uniform sampler2D iChannel3;
uniform float argand_Scale;
out vec4 argand_Color;
float iSurface = 1.0;
#line 1
`;
const FOOTER = `
void main() {
    vec4 color = vec4(0.0, 0.0, 0.0, 1.0);
    mainImage(color, gl_FragCoord.xy / argand_Scale);
    argand_Color = vec4(clamp(color.rgb, 0.0, 1.0), clamp(iSurface, 0.0, 1.0));
}
`;
// A model is drawn upside down, since the lowest row is read first. Light is added up in linear light.
const MODEL_VERTEX = `#version 300 es
precision highp float;
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec4 color;
uniform mat4 view, project;
uniform vec3 tint;
uniform float point;
out vec3 eye, facing, surface;
vec3 linear(vec3 c) { return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(0.04045, c)); }
void main() {
    vec4 at = view * vec4(position, 1.0);
    eye = at.xyz;
    facing = mat3(view) * normal;
    surface = linear(color.rgb) * linear(tint);
    gl_Position = project * at;
    gl_Position.y = -gl_Position.y;
    gl_PointSize = point;
}
`;
const MODEL_FRAGMENT = `#version 300 es
precision highp float;
in vec3 eye, facing, surface;
uniform vec3 light;
uniform float ambient;
uniform bool lit;
out vec4 color;
vec3 encoded(vec3 c) { return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c)); }
void main() {
    float level = 1.0;
    if (lit) {
        vec3 side = -cross(dFdx(eye), dFdy(eye)), n = normalize(facing);
        if (dot(n, side) < 0.0) n = -n;
        level = ambient + (1.0 - ambient) * max(dot(n, light), 0.0);
    }
    color = vec4(encoded(clamp(surface * level, 0.0, 1.0)), 1.0);
}
`;

// What is at fault is the source, not this computer.
export class SourceError extends Error { name = 'SourceError'; }

// The components of a uniform, and whether they are whole numbers.
const TYPES = {0x1406: [1], 0x8b50: [2], 0x8b51: [3], 0x8b52: [4], 0x1404: [1, true], 0x8b53: [2, true], 0x8b54: [3, true], 0x8b55: [4, true]};
const GIVEN = new Set(['iResolution', 'iTime', 'iTimeDelta', 'iFrameRate', 'iFrame', 'iChannelTime', 'iChannelResolution', 'iSampleRate', 'argand_Scale']);

export class Painter {
    // canvas: something with getContext, for a test; a canvas of its own where there is none.
    constructor(canvas = typeof OffscreenCanvas === 'undefined' ? document.createElement('canvas') : new OffscreenCanvas(1, 1)) {
        const gl = canvas.getContext('webgl2', {alpha: true, antialias: false, depth: false, stencil: false, powerPreference: 'high-performance'});
        if (!gl) throw new Error('no WebGL 2');
        this.gl = gl;
        const named = gl.getExtension('WEBGL_debug_renderer_info');
        this.renderer = String(gl.getParameter(named ? named.UNMASKED_RENDERER_WEBGL : gl.RENDERER));
        // One that draws with the processor is slower than the SDK's own way with a model, and reads back as slowly.
        this.software = /swiftshader|llvmpipe|softpipe|software|basic render/i.test(this.renderer);
        this.columns = this.rows = 0;
        this.framebuffer = gl.createFramebuffer();
        this.color = gl.createRenderbuffer();
        this.depth = gl.createRenderbuffer();
        this.nothing = gl.createVertexArray();
        this.noise = gl.createTexture();
        const bytes = new Uint8Array(NOISE * NOISE * 4);
        for (let i = 0, state = 0x9e3779b9; i < bytes.length; i++) {
            state ^= state << 13; state ^= state >>> 17; state ^= state << 5;
            bytes[i] = state >>> 24;
        }
        gl.bindTexture(gl.TEXTURE_2D, this.noise);
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, NOISE, NOISE, 0, gl.RGBA, gl.UNSIGNED_BYTE, bytes);
        gl.generateMipmap(gl.TEXTURE_2D);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR);
        gl.disable(gl.DITHER);
    }

    program(vertex, fragment) {
        const {gl} = this, made = gl.createProgram(), stages = [];
        try {
            for (const [kind, source] of [[gl.VERTEX_SHADER, vertex], [gl.FRAGMENT_SHADER, fragment]]) {
                const stage = gl.createShader(kind);
                stages.push(stage);
                gl.shaderSource(stage, source);
                gl.compileShader(stage);
                if (!gl.getShaderParameter(stage, gl.COMPILE_STATUS) && !gl.isContextLost())
                    throw new SourceError((gl.getShaderInfoLog(stage) ?? '').replace(/[\0\s]+$/, '') || 'It does not compile.');
                gl.attachShader(made, stage);
            }
            gl.linkProgram(made);
            if (gl.isContextLost()) throw new Error('the graphics processor is gone');
            if (!gl.getProgramParameter(made, gl.LINK_STATUS)) throw new SourceError(`It does not link: ${gl.getProgramInfoLog(made)}`.replace(/[\0\s]+$/, ''));
            return made;
        } catch (error) {
            gl.deleteProgram(made);
            throw error;
        } finally {
            for (const stage of stages) gl.deleteShader(stage);
        }
    }

    // The picture that is drawn to, at least so large.
    target(columns, rows) {
        const {gl} = this;
        gl.bindFramebuffer(gl.FRAMEBUFFER, this.framebuffer);
        if (columns > this.columns || rows > this.rows) {
            const most = gl.getParameter(gl.MAX_RENDERBUFFER_SIZE), w = Math.max(columns, this.columns), h = Math.max(rows, this.rows);
            if (w > most || h > most) throw new Error(`${columns} by ${rows} is more than it draws`);
            for (const [buffer, format, at] of [[this.color, gl.RGBA8, gl.COLOR_ATTACHMENT0], [this.depth, gl.DEPTH_COMPONENT24, gl.DEPTH_ATTACHMENT]]) {
                gl.bindRenderbuffer(gl.RENDERBUFFER, buffer);
                gl.renderbufferStorage(gl.RENDERBUFFER, format, w, h);
                gl.framebufferRenderbuffer(gl.FRAMEBUFFER, at, gl.RENDERBUFFER, buffer);
            }
            this.columns = this.rows = 0;
            if (gl.checkFramebufferStatus(gl.FRAMEBUFFER) !== gl.FRAMEBUFFER_COMPLETE) throw new Error('nothing to draw to');
            this.columns = w; this.rows = h;
        }
        gl.viewport(0, 0, columns, rows);
    }
    read(columns, rows, pixels) {
        const {gl} = this;
        gl.readPixels(0, 0, columns, rows, gl.RGBA, gl.UNSIGNED_BYTE, pixels);
        if (gl.isContextLost() || gl.getError()) throw new Error('the graphics processor did not draw');
    }

    compile(source) {
        const {gl} = this, name = this.program(EVERYWHERE, HEADER + source + FOOTER), at = word => gl.getUniformLocation(name, word);
        gl.useProgram(name);
        for (let i = 0; i < 4; i++) gl.uniform1i(at(`iChannel${i}`), i);
        gl.uniform3fv(at('iChannelResolution'), [0, 1, 2, 3].flatMap(() => [NOISE, NOISE, 1]));
        gl.uniform1f(at('iSampleRate'), 44100);
        const own = new Map();
        for (let i = 0, n = gl.getProgramParameter(name, gl.ACTIVE_UNIFORMS); i < n; i++) {
            const {name: word, type, size} = gl.getActiveUniform(name, i), plain = word.replace(/\[0\]$/, '');
            if (TYPES[type] && !GIVEN.has(plain)) own.set(plain, {at: at(word), size, type: TYPES[type]});
        }
        return {name, own, at: Object.fromEntries([...GIVEN].map(word => [word, at(word)]))};
    }
    // values: [name, Float32Array] of each uniform of its own that is given.
    draw(program, {columns, rows, scale, frame, time, delta, values}, pixels) {
        const {gl} = this, {at, own} = program;
        this.target(columns, rows);
        gl.disable(gl.DEPTH_TEST);
        gl.useProgram(program.name);
        gl.bindVertexArray(this.nothing);
        for (let i = 0; i < 4; i++) { gl.activeTexture(gl.TEXTURE0 + i); gl.bindTexture(gl.TEXTURE_2D, this.noise); }
        gl.uniform3f(at.iResolution, Math.floor(columns / scale), Math.floor(rows / scale), 1);
        gl.uniform1f(at.argand_Scale, scale);
        gl.uniform1f(at.iTime, time);
        gl.uniform1f(at.iTimeDelta, delta);
        gl.uniform1f(at.iFrameRate, delta > 0 ? 1 / delta : 60);
        gl.uniform1i(at.iFrame, frame & 0x7fffffff);
        gl.uniform1fv(at.iChannelTime, [time, time, time, time]);
        for (const [word, numbers] of values) {
            const uniform = own.get(word);
            if (!uniform) continue;
            const [each, whole] = uniform.type, count = Math.min(Math.floor(numbers.length / each), uniform.size);
            if (!count) continue;
            const some = numbers.subarray(0, count * each);
            gl[`uniform${each}${whole ? 'i' : 'f'}v`](uniform.at, whole ? Int32Array.from(some, v => Math.max(-2147483520, Math.min(2147483520, Math.round(v)))) : some);
        }
        gl.drawArrays(gl.TRIANGLES, 0, 3);
        this.read(columns, rows, pixels);
        // The lowest row is read first.
        const row = columns * 4, held = new Uint8Array(row);
        for (let upper = 0, lower = (rows - 1) * row; upper < lower; upper += row, lower -= row) {
            held.set(pixels.subarray(upper, upper + row));
            pixels.copyWithin(upper, lower, lower + row);
            pixels.set(held, lower);
        }
    }
    release(program) { this.gl.deleteProgram(program.name); }

    // kind: 0 triangles, 1 lines, 2 points; vertices: 28 bytes each, a position, a normal and a color.
    load(kind, vertices) {
        const {gl} = this;
        if (!this.models) {
            const name = this.program(MODEL_VERTEX, MODEL_FRAGMENT);
            this.models = {name, at: Object.fromEntries(['view', 'project', 'tint', 'point', 'light', 'ambient', 'lit'].map(word => [word, gl.getUniformLocation(name, word)]))};
        }
        const array = gl.createVertexArray(), buffer = gl.createBuffer();
        gl.bindVertexArray(array);
        gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
        gl.bufferData(gl.ARRAY_BUFFER, vertices, gl.STATIC_DRAW);
        for (const [i, size, type, normalized, offset] of [[0, 3, gl.FLOAT, false, 0], [1, 3, gl.FLOAT, false, 12], [2, 4, gl.UNSIGNED_BYTE, true, 24]]) {
            gl.enableVertexAttribArray(i);
            gl.vertexAttribPointer(i, size, type, normalized, 28, offset);
        }
        if (gl.isContextLost() || gl.getError()) { this.unload({array, buffer}); throw new Error('the model was not taken'); }
        return {array, buffer, kind: [gl.TRIANGLES, gl.LINES, gl.POINTS][kind], count: vertices.byteLength / 28};
    }
    drawModel(model, {columns, rows, view, project, light, ambient, tint, background, point}, pixels) {
        const {gl, models: {name, at}} = this;
        this.target(columns, rows);
        gl.enable(gl.DEPTH_TEST);
        gl.depthFunc(gl.LEQUAL);
        gl.clearColor(background[0] / 255, background[1] / 255, background[2] / 255, background[3] / 255);
        gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
        gl.useProgram(name);
        gl.bindVertexArray(model.array);
        gl.uniformMatrix4fv(at.view, false, view);
        gl.uniformMatrix4fv(at.project, false, project);
        gl.uniform3f(at.tint, tint[0] / 255, tint[1] / 255, tint[2] / 255);
        gl.uniform3fv(at.light, light);
        gl.uniform1f(at.ambient, ambient);
        gl.uniform1i(at.lit, model.kind === gl.TRIANGLES && light.some(v => v !== 0) ? 1 : 0);
        gl.uniform1f(at.point, Math.max(point, 1));
        gl.drawArrays(model.kind, 0, model.count);
        this.read(columns, rows, pixels);
    }
    unload(model) { this.gl.deleteVertexArray(model.array); this.gl.deleteBuffer(model.buffer); }
}

// One for a thread, made when something is first to be drawn: a browser has only so many.
let shared;
function ours() {
    if (shared === undefined) {
        try { shared = new Painter(); } catch { shared = null; }
    }
    return shared;
}

// The imports of apps/kit/kit_web.c. state.memory is the program's memory. A number above 0 is a program or a model, and the
// others say why there is none.
const UNSUPPORTED = -1, AT_FAULT = -2, FAILED = -3;
export function painterImports(state, find = ours) {
    const decoder = new TextDecoder(), encoder = new TextEncoder(), things = new Map();
    let last = 0;
    const bytes = (at, n) => new Uint8Array(state.memory.buffer, at, n);
    const text = (at, n) => decoder.decode(bytes(at, n).slice());
    const keep = thing => { things.set(++last, thing); return last; };
    const done = act => { try { act(); return 0; } catch { return FAILED; } };
    return {
        gpu_compile(source, n, why, capacity) {
            const painter = find();
            if (!painter || painter.gl.isContextLost()) return UNSUPPORTED;
            try { return keep(painter.compile(text(source, n))); } catch (error) {
                if (!(error instanceof SourceError)) return FAILED;
                if (capacity) {
                    const room = bytes(why, capacity);
                    room[encoder.encodeInto(error.message, room.subarray(0, capacity - 1)).written] = 0;
                }
                return AT_FAULT;
            }
        },
        // values: four words each: a name, its length, the numbers, and how many.
        gpu_draw(program, columns, rows, scale, frame, time, delta, values, count, pixels) {
            return done(() => {
                const words = new Uint32Array(state.memory.buffer, values, count * 4), given = [];
                for (let i = 0; i < count * 4; i += 4) given.push([text(words[i], words[i + 1]), new Float32Array(state.memory.buffer, words[i + 2], words[i + 3])]);
                find().draw(things.get(program), {columns, rows, scale, frame, time, delta, values: given}, bytes(pixels, columns * rows * 4));
            });
        },
        gpu_release(program) { done(() => find().release(things.get(program))); things.delete(program); },
        gpu_load(kind, vertices, count) {
            const painter = find();
            if (!painter || painter.software || painter.gl.isContextLost()) return UNSUPPORTED;
            try { return keep(painter.load(kind, bytes(vertices, count * 28))); } catch { return FAILED; }
        },
        // view: 36 numbers, the two matrices, the light and how much of it is everywhere; two colors.
        gpu_model(model, columns, rows, view, tint, background, point, pixels) {
            return done(() => {
                const numbers = new Float32Array(state.memory.buffer, view, 36);
                find().drawModel(things.get(model), {columns, rows, point, view: numbers.subarray(0, 16), project: numbers.subarray(16, 32), light: numbers.subarray(32, 35),
                    ambient: numbers[35], tint: bytes(tint, 4), background: bytes(background, 4)}, bytes(pixels, columns * rows * 4));
            });
        },
        gpu_unload(model) { done(() => find().unload(things.get(model))); things.delete(model); },
    };
}

// A scene on the page: the cell canvas, a real (visually hidden) textarea
// that takes keyboard text, IME composition, copy, cut and paste, pointer and
// wheel routing to cells, the scene's links, and an accessible text mirror of the scene's elements,
// values and focus. Input goes to the scene at its current time.
import {BUTTON, KEY, MOD, POINTER} from './argand.mjs';
import {CellCanvas} from './canvas.mjs';
import {Clipboard, browserChord} from './clipboard.mjs';
import {Links} from './links.mjs';
import {h} from './dom.mjs';

const NAMED = {
    Escape: KEY.ESCAPE, Enter: KEY.ENTER, Backspace: KEY.BACKSPACE, Insert: KEY.INSERT, Delete: KEY.DELETE,
    Home: KEY.HOME, End: KEY.END, PageUp: KEY.PAGE_UP, PageDown: KEY.PAGE_DOWN, ArrowUp: KEY.UP, ArrowDown: KEY.DOWN,
    ArrowLeft: KEY.LEFT, ArrowRight: KEY.RIGHT,
};
for (let i = 1; i <= 12; i++) NAMED[`F${i}`] = KEY.F1 + i - 1;

const modifiers = e => (e.shiftKey ? MOD.SHIFT : 0) | (e.altKey ? MOD.ALT : 0) | (e.ctrlKey ? MOD.CONTROL : 0) |
                       (e.metaKey ? MOD.SUPER : 0);
const BUTTONS = [BUTTON.PRIMARY, BUTTON.MIDDLE, BUTTON.SECONDARY];
const pressedBits = e => (e.buttons & 1 ? BUTTON.PRIMARY : 0) | (e.buttons & 2 ? BUTTON.SECONDARY : 0) |
                         (e.buttons & 4 ? BUTTON.MIDDLE : 0);

export class Stage {
    // options.label names the stage; options.onInput(kind, result) runs after
    // input reached the scene; options.pointer(kind, cell, event) and
    // options.key(event), when given, see pointer and key events first and
    // return false to let the scene have them (the Workshop's editing tools);
    // options.typing() says whether text, paste and composition go to the
    // scene (false while the Workshop edits the layout).
    constructor(root, {label = 'Scene', onInput = () => {}, pointer = null, key = null, typing = () => true, cellWidth = 8} = {}) {
        this.root = root; this.onInput = onInput; this.pointerHandler = pointer; this.keyHandler = key; this.typing = typing;
        this.scene = null; this.frame = null;
        this.canvas = h('canvas', {class: 'cells', 'aria-hidden': 'true'});
        // Always in the accessibility tree: focus, the focused element's text
        // and the values, described on the input that has keyboard focus.
        this.summary = h('div', {class: 'sr-only', id: `${label.replace(/\W+/g, '-').toLowerCase()}-summary`});
        this.input = h('textarea', {class: 'stage-input', 'aria-label': `${label}: keyboard and text input`, autocomplete: 'off',
                                    autocapitalize: 'off', spellcheck: false, rows: 1, 'aria-describedby': this.summary.id});
        this.overlay = h('div', {class: 'stage-overlay'});
        this.surface = h('div', {class: 'stage-surface'}, this.canvas, this.overlay, this.input, this.summary);
        this.status = h('p', {class: 'stage-status', role: 'status', 'aria-live': 'polite'});
        root.append(this.surface);
        this.cells = new CellCanvas(this.canvas, {cellWidth});
        this.composing = false;
        this.wheelAccumulator = {x: 0, y: 0};
        this.bind();
    }

    attach(scene) { this.scene = scene; }

    paint() {
        if (!this.scene) return null;
        this.frame = this.scene.render();
        this.cells.draw(this.frame);
        this.links.take(this.scene.links());
        return this.frame;
    }

    deliver(kind, call) {
        if (!this.scene) return;
        const result = call(this.scene);
        if (!result.ok) this.status.textContent = `${kind}: ${result.error}`;
        // A key the browser has no event for (Ctrl+Insert, Shift+Delete).
        const copied = kind === 'clipboard' ? '' : this.scene.copied;
        if (copied) this.clipboard.put(copied);
        this.paint();
        this.onInput(kind, result);
        return result;
    }

    bind() {
        const {canvas, input} = this;
        const focusInput = () => input.focus({preventScroll: true});
        input.addEventListener('keydown', e => {
            if (e.isComposing || e.keyCode === 229 || e.key === 'Tab') return;
            if (this.keyHandler && this.keyHandler(e) !== false) { e.preventDefault(); return; }
            if (browserChord(e)) return;        // copy, cut and paste come as events
            if (e.metaKey && !e.ctrlKey && e.key.toLowerCase() === 'a' && this.typing()) {
                e.preventDefault();
                this.deliver('clipboard', s => s.clipboard('all'));
                return;
            }
            const named = NAMED[e.key];
            if (named !== undefined) {
                e.preventDefault();
                this.deliver('key', s => s.key(named, modifiers(e)));
            } else if ((e.ctrlKey || e.altKey) && !e.metaKey && [...e.key].length === 1) {
                e.preventDefault();
                this.deliver('key', s => s.key(e.key.codePointAt(0), modifiers(e)));
            }
        });
        input.addEventListener('compositionstart', () => { this.composing = true; });
        input.addEventListener('compositionend', e => {
            this.composing = false;
            this.clipboard.typed(e);
            if (e.data && this.typing()) this.deliver('text', s => s.text(e.data));
        });
        input.addEventListener('input', e => {
            if (this.composing || e.isComposing) return;
            const text = this.clipboard.typed(e);
            if (text && e.inputType !== 'insertFromPaste' && this.typing()) this.deliver('text', s => s.text(text));
        });
        input.addEventListener('focus', () => this.surface.classList.add('focused'));
        input.addEventListener('blur', () => this.surface.classList.remove('focused'));

        let captured = null;
        this.links = new Links(canvas);
        this.clipboard = new Clipboard(canvas, input, {
            ask: kind => {
                if (!this.scene || !this.typing()) return null;
                this.deliver('clipboard', s => s.clipboard(kind));
                return this.scene.copied;
            },
            paste: text => { if (this.typing()) this.deliver('paste', s => s.text(text, {paste: true})); },
            cancel: () => { captured = null; this.deliver('pointer', s => s.pointer(POINTER.CANCEL, 0, 0)); },
        });
        const route = (kind, e, button = 0) => {
            const at = this.cells.cellAt(e.clientX, e.clientY);
            if (this.pointerHandler && this.pointerHandler(kind, at, e) !== false) return;
            if (kind === POINTER.DOWN) this.links.press(at, e); else if (kind === POINTER.UP) this.links.release(at); else this.links.hover(at);
            this.deliver('pointer', s => s.pointer(kind, at.x, at.y, button, pressedBits(e), modifiers(e)));
        };
        canvas.addEventListener('pointerdown', e => {
            focusInput();
            e.preventDefault();
            captured = e.pointerId;
            route(POINTER.DOWN, e, BUTTONS[e.button] ?? 0);
            // Over text the press also opens the browser's menu, and a finger the keyboard.
            if (Clipboard.opens(e) && this.typing() && this.scene?.takesText) this.clipboard.hold(e);
            else canvas.setPointerCapture(e.pointerId);
        });
        canvas.addEventListener('pointermove', e => {
            const at = this.cells.cellAt(e.clientX, e.clientY);
            if (captured === e.pointerId || at.inside) route(POINTER.MOVE, e);
        });
        canvas.addEventListener('pointerup', e => {
            if (captured !== e.pointerId) return;
            captured = null;
            route(POINTER.UP, e, BUTTONS[e.button] ?? 0);
        });
        const cancel = e => {
            if (captured !== e.pointerId) return;
            captured = null;
            if (this.pointerHandler && this.pointerHandler(POINTER.CANCEL, this.cells.cellAt(e.clientX, e.clientY), e) !== false) return;
            this.deliver('pointer', s => s.pointer(POINTER.CANCEL, 0, 0));
        };
        canvas.addEventListener('pointercancel', cancel);
        canvas.addEventListener('lostpointercapture', cancel);
        canvas.addEventListener('wheel', e => {
            if (!this.scene || (this.pointerHandler && this.pointerHandler('wheel', null, e) !== false)) return;
            const lines = e.deltaMode === 1 ? 1 : e.deltaMode === 2 ? 20 : 1 / 40;
            const acc = this.wheelAccumulator;
            acc.x += e.deltaX * lines; acc.y += e.deltaY * lines;
            const dx = Math.trunc(acc.x), dy = Math.trunc(acc.y);
            if (!dx && !dy) { e.preventDefault(); return; }
            acc.x -= dx; acc.y -= dy;
            const at = this.cells.cellAt(e.clientX, e.clientY);
            const r = this.deliver('wheel', s => s.wheel(at.x, at.y, dx, dy, modifiers(e)));
            if (r?.ok && this.scene.consumed) e.preventDefault();
        }, {passive: false});
    }
}

// The text mirror: what a screen reader needs from the scene, from the
// scene's own description (info) and its live state (snapshot "live").
const TEXT_KEYS = ['label', 'text', 'title', 'caption', 'placeholder', 'message', 'name'];
const VALUE_KEYS = ['value', 'checked', 'selected', 'minimum', 'maximum', 'progress'];

function texts(resolved, depth = 0, out = []) {
    if (!resolved || typeof resolved !== 'object' || depth > 2) return out;
    for (const [k, v] of Object.entries(resolved)) {
        if (typeof v === 'string' && TEXT_KEYS.includes(k) && v.trim()) out.push(v);
        else if (Array.isArray(v) && TEXT_KEYS.some(t => k.startsWith(t))) v.forEach(x => typeof x === 'string' ? out.push(x) : texts(x, depth + 1, out));
        else if (Array.isArray(v) && (k === 'items' || k === 'messages' || k === 'lines' || k === 'options')) v.forEach(x => typeof x === 'string' ? out.push(x) : texts(x, depth + 1, out));
    }
    return out;
}

export function describeScene(info, live) {
    if (!info) return {elements: [], values: [], focus: null};
    const focus = live?.focus ?? null;
    const elements = info.elements.map(e => {
        // A prompt or editor that input changed holds its text in the live
        // state; that text replaces the authored one.
        const edited = live?.saved?.[e.id]?.text;
        const r = typeof edited === 'string' ? {...(e.resolved ?? {}), text: edited} : e.resolved ?? {};
        const values = VALUE_KEYS.filter(k => typeof r[k] === 'number' || typeof r[k] === 'boolean').map(k => `${k} ${r[k]}`);
        return {id: e.id, op: e.op, texts: texts(r), values, focused: e.id === focus};
    });
    const values = Object.entries(info.values ?? {}).map(([path, v]) => ({path, value: v}));
    return {elements, values, focus};
}

export function summarize(description) {
    const {elements, values, focus} = description;
    const focused = elements.find(e => e.focused);
    return [focus ? `Focus: ${focus}${focused?.texts.length ? `, "${focused.texts.join(' / ')}"` : ''}.` : 'No element has focus.',
            `${elements.length} elements.`,
            values.length ? `Values: ${values.slice(0, 12).map(v => `${v.path} ${typeof v.value === 'number' ? +v.value.toPrecision(6) : JSON.stringify(v.value)}`).join(', ')}.` : '']
        .filter(Boolean).join(' ');
}

export function renderMirror(container, description) {
    const {elements, values, focus} = description;
    const meaningful = elements.filter(e => e.texts.length || e.values.length || e.focused);
    container.replaceChildren(...[
        h('p', {class: 'mirror-focus', text: focus ? `Focus: ${focus}` : 'No element has focus.'}),
        h('h3', {text: `Elements (${elements.length})`}),
        h('ul', {class: 'mirror-elements'},
          (meaningful.length ? meaningful : elements.slice(0, 12)).map(e =>
              h('li', {class: e.focused ? 'focused' : ''}, h('code', {text: e.id}), ` ${e.op}`,
                e.texts.length ? h('span', {class: 'mirror-text', text: ` "${e.texts.join(' / ')}"`}) : null,
                e.values.length ? h('span', {class: 'mirror-values', text: ` (${e.values.join(', ')})`}) : null,
                e.focused ? h('strong', {text: ' focused'}) : null))),
        values.length ? h('h3', {text: `Values (${values.length})`}) : null,
        values.length ? h('ul', {class: 'mirror-values-list'},
                          values.map(v => h('li', {}, h('code', {text: v.path}), ` ${typeof v.value === 'number' ? +v.value.toPrecision(6) : JSON.stringify(v.value)}`))) : null,
    ].filter(Boolean));
}
